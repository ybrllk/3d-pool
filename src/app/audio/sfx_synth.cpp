#include "app/audio/sfx_synth.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::audio {

namespace {

constexpr double kPi = 3.14159265358979323846;

// xorshift32: tiny deterministic generator for natural variation.
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    double uni() { return (next() >> 8) * (1.0 / 16777216.0); }   // [0,1)
    double bip() { return uni() * 2.0 - 1.0; }                     // [-1,1)
};

struct Mode {
    double freq;
    double decay; // 1/s
    double amp;
};

void addModes(std::vector<float>& out, const Mode* modes, int count, double startSec, double gain) {
    const std::size_t start = static_cast<std::size_t>(startSec * kSampleRate);
    for (int m = 0; m < count; ++m) {
        const double w = 2.0 * kPi * modes[m].freq / kSampleRate;
        const double k = std::exp(-modes[m].decay / kSampleRate);
        double env = modes[m].amp * gain;
        for (std::size_t i = start; i < out.size(); ++i) {
            out[i] += static_cast<float>(env * std::sin(w * static_cast<double>(i - start)));
            env *= k;
            if (env < 1e-5) break;
        }
    }
}

// One-pole filtered noise burst with an exponential envelope.
void addNoise(std::vector<float>& out, Rng& rng, double startSec, double decay, double gain, double brightness) {
    const std::size_t start = static_cast<std::size_t>(startSec * kSampleRate);
    const double k = std::exp(-decay / kSampleRate);
    const double a = std::clamp(brightness, 0.01, 1.0);
    double env = gain, lp = 0.0;
    for (std::size_t i = start; i < out.size(); ++i) {
        lp += a * (rng.bip() - lp);
        out[i] += static_cast<float>(env * lp);
        env *= k;
        if (env < 1e-5) break;
    }
}

void normalise(std::vector<float>& s, double peak) {
    float m = 0.0f;
    for (float v : s) m = std::max(m, std::abs(v));
    if (m < 1e-9f) return;
    const float g = static_cast<float>(peak) / m;
    for (float& v : s) v *= g;
    // Short fade-out so the tail never clicks.
    const std::size_t fade = std::min<std::size_t>(s.size(), 64);
    for (std::size_t i = 0; i < fade; ++i) s[s.size() - 1 - i] *= static_cast<float>(i) / static_cast<float>(fade);
}

} // namespace

const char* sfxName(Sfx s) {
    switch (s) {
        case Sfx::CueStrike: return "cue_strike";
        case Sfx::BallClack: return "ball_clack";
        case Sfx::RailThump: return "rail_thump";
        case Sfx::PocketDrop: return "pocket_drop";
        case Sfx::PocketRattle: return "pocket_rattle";
        case Sfx::UiTick: return "ui_tick";
        case Sfx::UiConfirm: return "ui_confirm";
        case Sfx::Countdown: return "countdown";
        case Sfx::Foul: return "foul";
        case Sfx::Count: break;
    }
    return "unknown";
}

PcmBuffer synthesize(Sfx type, double intensity, uint32_t seed) {
    const double I = std::clamp(intensity, 0.0, 1.0);
    Rng rng(seed * 2654435761u + static_cast<uint32_t>(type) * 97u + 1u);
    const double det = 1.0 + 0.03 * rng.bip(); // per-variation detune
    PcmBuffer b{};
    auto alloc = [&](double sec) { b.samples.assign(static_cast<std::size_t>(sec * kSampleRate), 0.0f); };
    // Louder hits are also brighter; the final peak follows a perceptual loudness curve.
    const double peak = 0.12 + 0.83 * std::pow(I, 0.7);

    switch (type) {
        case Sfx::CueStrike: {
            alloc(0.12);
            const Mode m[] = {{310.0 * det, 55.0, 1.0}, {720.0 * det, 90.0, 0.45}, {2100.0 * det, 160.0, 0.18 + 0.25 * I}};
            addModes(b.samples, m, 3, 0.0, 1.0);
            addNoise(b.samples, rng, 0.0, 420.0, 0.5 + 0.6 * I, 0.25 + 0.5 * I);
            break;
        }
        case Sfx::BallClack: {
            alloc(0.09);
            const double bright = 1.0 + 0.06 * I;
            const Mode m[] = {{3150.0 * det * bright, 62.0, 1.0},
                              {4720.0 * det * bright, 85.0, 0.55},
                              {7050.0 * det * bright, 130.0, 0.25 + 0.3 * I}};
            addModes(b.samples, m, 3, 0.0, 1.0);
            addNoise(b.samples, rng, 0.0, 900.0, 0.8, 0.6 + 0.35 * I);
            break;
        }
        case Sfx::RailThump: {
            alloc(0.20);
            const Mode m[] = {{105.0 * det, 24.0, 1.0}, {240.0 * det, 40.0, 0.4}, {610.0 * det, 90.0, 0.12 + 0.2 * I}};
            addModes(b.samples, m, 3, 0.0, 1.0);
            addNoise(b.samples, rng, 0.0, 120.0, 0.35, 0.08 + 0.12 * I);
            break;
        }
        case Sfx::PocketDrop: {
            alloc(0.55);
            // Soft leather thud, then the ball settling in the net
            const Mode thud[] = {{128.0 * det, 20.0, 1.0}, {300.0 * det, 45.0, 0.35}};
            addModes(b.samples, thud, 2, 0.0, 1.0);
            double t = 0.05 + 0.02 * rng.uni();
            double g = 0.45;
            for (int i = 0; i < 6 && t < 0.48; ++i) {
                const Mode tick[] = {{(900.0 + 500.0 * rng.uni()) * det, 140.0, 1.0}};
                addModes(b.samples, tick, 1, t, g);
                addNoise(b.samples, rng, t, 300.0, g * 0.4, 0.2);
                t += 0.04 + 0.07 * rng.uni();
                g *= 0.62;
            }
            break;
        }
        case Sfx::PocketRattle: {
            alloc(0.30);
            double t = 0.0;
            double g = 1.0;
            for (int i = 0; i < 4; ++i) {
                const Mode m[] = {{2400.0 * det * (1.0 + 0.1 * rng.bip()), 95.0, 1.0}, {520.0 * det, 50.0, 0.6}};
                addModes(b.samples, m, 2, t, g);
                t += 0.035 + 0.03 * rng.uni();
                g *= 0.55;
            }
            break;
        }
        case Sfx::UiTick: {
            alloc(0.035);
            const Mode m[] = {{1850.0, 140.0, 1.0}};
            addModes(b.samples, m, 1, 0.0, 1.0);
            break;
        }
        case Sfx::UiConfirm: {
            alloc(0.22);
            const Mode m1[] = {{880.0, 22.0, 1.0}, {1760.0, 40.0, 0.25}};
            const Mode m2[] = {{1318.5, 18.0, 1.0}, {2637.0, 35.0, 0.2}};
            addModes(b.samples, m1, 2, 0.0, 1.0);
            addModes(b.samples, m2, 2, 0.07, 1.0);
            break;
        }
        case Sfx::Countdown: {
            alloc(0.16);
            const Mode m[] = {{988.0, 14.0, 1.0}, {1976.0, 30.0, 0.15}};
            addModes(b.samples, m, 2, 0.0, 1.0);
            break;
        }
        case Sfx::Foul: {
            alloc(0.34);
            const Mode m[] = {{196.0, 9.0, 1.0}, {392.0, 12.0, 0.5}, {588.0, 16.0, 0.3}, {233.1, 10.0, 0.6}};
            addModes(b.samples, m, 4, 0.0, 1.0);
            break;
        }
        case Sfx::Count: break;
    }
    const bool ui = type == Sfx::UiTick || type == Sfx::UiConfirm || type == Sfx::Countdown || type == Sfx::Foul;
    normalise(b.samples, ui ? 0.55 : peak);
    return b;
}

Sfx sfxForImpact(ImpactType type) {
    switch (type) {
        case ImpactType::CueStrike: return Sfx::CueStrike;
        case ImpactType::BallBall: return Sfx::BallClack;
        case ImpactType::BallCushion: return Sfx::RailThump;
        case ImpactType::BallJaw: return Sfx::PocketRattle;
        case ImpactType::BallPocketed: return Sfx::PocketDrop;
    }
    return Sfx::BallClack;
}

double impactGain(ImpactType type, double impulse) {
    // Impulse of a full-power collision for each kind (N*s), the top of the curve.
    double full = 0.9;
    switch (type) {
        case ImpactType::CueStrike: full = 1.4; break;
        case ImpactType::BallBall: full = 0.9; break;
        case ImpactType::BallCushion: full = 1.1; break;
        case ImpactType::BallJaw: full = 0.8; break;
        case ImpactType::BallPocketed: return 0.85; // Pocket drops always read clearly
    }
    const double x = std::clamp(std::abs(impulse) / full, 0.0, 1.0);
    return x <= 0.0 ? 0.0 : std::clamp(0.08 + 0.92 * std::sqrt(x), 0.0, 1.0);
}

StereoGain panLaw(double pan) {
    const double p = std::clamp(pan, -1.0, 1.0);
    const double a = (p + 1.0) * kPi * 0.25;
    return {std::cos(a), std::sin(a)};
}

double toRaylibPan(double pan) { return 0.5 - 0.5 * std::clamp(pan, -1.0, 1.0); }

std::vector<int16_t> toPcm16(const PcmBuffer& b) {
    std::vector<int16_t> out(b.samples.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        const double v = std::clamp(static_cast<double>(b.samples[i]), -1.0, 1.0);
        out[i] = static_cast<int16_t>(std::lround(v * 32767.0));
    }
    return out;
}

double peakAbs(const PcmBuffer& b) {
    double m = 0.0;
    for (float v : b.samples) m = std::max(m, static_cast<double>(std::abs(v)));
    return m;
}

double rms(const PcmBuffer& b) {
    if (b.samples.empty()) return 0.0;
    double s = 0.0;
    for (float v : b.samples) s += static_cast<double>(v) * v;
    return std::sqrt(s / static_cast<double>(b.samples.size()));
}

} // namespace snooker::audio
