#include "app/audio/sfx_synth.hpp"

#include "app/audio/dsp.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace snooker::audio {

namespace {

constexpr double kPi = 3.14159265358979323846;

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

constexpr double kBallMass = 0.170, kBallRadius = 0.028575, kSoundSpeed = 343.0; // SI
constexpr double kRaw = 0.4; // Head room: the recipes add up to more than 1

double peakOf(const std::vector<double>& s) {
    double m = 1e-12;
    for (double v : s) m = std::max(m, std::abs(v));
    return m;
}

void add(std::vector<float>& out, const std::vector<double>& s, double gain) {
    for (std::size_t i = 0; i < std::min(out.size(), s.size()); ++i) out[i] += static_cast<float>(s[i] * gain);
}

// Fades in over a few milliseconds: soft things take a moment to give.
void softStart(std::vector<float>& s, double seconds) {
    for (std::size_t i = 0; i < s.size(); ++i) s[i] *= static_cast<float>(1.0 - std::exp(-static_cast<double>(i) / kSampleRate / seconds));
}

// The sound a hard ball sends out when it is pushed for `contact` seconds (Koss and Alfredson): the
// push, filtered by the ball's own size. Worked out at four times the rate, because the push is short.
constexpr int kFine = 4;
std::vector<double> push(double contact, double seconds) {
    const double rate = kSampleRate * kFine, w = kSoundSpeed / kBallRadius;
    const auto n = static_cast<std::size_t>(seconds * rate);
    const std::complex<double> z = std::exp(std::complex<double>(-w, w) / rate);
    std::complex<double> s{};
    std::vector<double> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / rate;
        s = s * z + (t < contact ? std::pow(std::max(std::sin(kPi * t / contact), 0.0), 1.5) : 0.0);
        x[i] = s.real() - s.imag();
    }
    std::vector<double> d(n);
    for (std::size_t i = 1; i + 1 < n; ++i) d[i] = x[i + 1] - x[i - 1];
    return d;
}
// Down to the normal rate, the loudest point at 1.
std::vector<double> coarse(const std::vector<double>& x) {
    const std::size_t n = powerOfTwo(x.size()), m = n / kFine, top = m / 2;
    std::vector<std::complex<double>> s(n);
    std::copy(x.begin(), x.end(), s.begin());
    sharedFft(n).forward(s.data());
    std::vector<std::complex<double>> y(m);
    for (std::size_t i = 0; i < top; ++i) {
        const double keep = std::clamp((1.0 - static_cast<double>(i) / static_cast<double>(top)) / 0.08, 0.0, 1.0);
        y[i] = s[i] * keep;
        if (i > 0) y[m - i] = s[n - i] * keep;
    }
    sharedFft(m).inverse(y.data());
    std::vector<double> out(x.size() / kFine);
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = y[i].real();
    const double k = 1.0 / peakOf(out);
    for (double& v : out) v *= k;
    return out;
}

// A burst of noise between f0 and f1 Hz that dies away; its loudest point is at `gain`.
template <typename Shape>
void addBurst(std::vector<float>& out, Rng& rng, double f0, double f1, double gain, Shape shape) {
    std::vector<double> n = bandNoise(rng, out.size(), f0, f1);
    for (std::size_t i = 0; i < n.size(); ++i) n[i] *= shape(static_cast<double>(i) / kSampleRate);
    add(out, n, gain / peakOf(n));
}

// Scales and fades out, so that the tail never clicks.
void finish(std::vector<float>& s, double gain) {
    for (float& v : s) v *= static_cast<float>(gain);
    const std::size_t fade = std::min<std::size_t>(s.size(), 64);
    for (std::size_t i = 0; i < fade; ++i) s[s.size() - 1 - i] *= static_cast<float>(i) / static_cast<float>(fade);
}

// Impulse of about the hardest hit of each kind (N*s).
double fullImpulse(ImpactType type) {
    switch (type) {
        case ImpactType::CueStrike: return 2.21;
        case ImpactType::BallBall: return 2.08;
        case ImpactType::BallCushion: return 1.82;
        case ImpactType::BallJaw: return 1.04;
        case ImpactType::BallPocketed: break;
    }
    return 1.0;
}

} // namespace

const char* sfxName(Sfx s) {
    switch (s) {
        case Sfx::CueStrike: return "cue_strike";
        case Sfx::BallClack: return "ball_clack";
        case Sfx::RailThump: return "rail_thump";
        case Sfx::PocketDrop: return "pocket_drop";
        case Sfx::PocketRattle: return "pocket_rattle";
        case Sfx::TableThump: return "table_thump";
        case Sfx::UiTick: return "ui_tick";
        case Sfx::UiConfirm: return "ui_confirm";
        case Sfx::Countdown: return "countdown";
        case Sfx::Foul: return "foul";
        case Sfx::Count: break;
    }
    return "unknown";
}

PcmBuffer synthesize(Sfx type, double hardness, uint32_t seed) {
    const double h = std::clamp(hardness, 0.0, 1.0);
    Rng rng(seed * 2654435761u + static_cast<uint32_t>(type) * 97u + 1u);
    PcmBuffer b{};
    auto alloc = [&](double sec) { b.samples.assign(static_cast<std::size_t>(sec * kSampleRate), 0.0f); };
    double gain = kRaw * hardnessGain(h);

    switch (type) {
        case Sfx::CueStrike: {
            alloc(0.12);
            const double k = std::min(1.0, h * fullImpulse(ImpactType::CueStrike) / kBallMass / 10.0), det = 1.0 + 0.03 * rng.bip();
            const Mode m[] = {{172.0 * det, 75.0, 0.10}, {365.0 * det, 150.0, 0.42}, {760.0 * det, 420.0, 1.0}, {855.0 * det, 380.0, 0.75},
                              {1750.0 * det, 420.0, 0.16 + 0.08 * k}, {2160.0 * det, 480.0, 0.20 + 0.14 * k}, {2520.0 * det, 520.0, 0.12 + 0.12 * k}};
            addModes(b.samples, m, 7, 0.0, 0.9);
            softStart(b.samples, 1.2e-4);
            add(b.samples, coarse(push(1.0e-3 * (1.25 - 0.35 * k), 0.02)), 0.55);
            addBurst(b.samples, rng, 1200.0, 7000.0, 0.10 * (0.4 + k), [](double t) { return std::exp(-150.0 * t); });
            break;
        }
        case Sfx::BallClack: {
            alloc(0.09);
            const double v = std::max(h * fullImpulse(ImpactType::BallBall) / (kBallMass * 0.975), 0.02); // m/s
            // Soft hits push for longer and sound rounder. The times are those heard at a real table: about
            // 0.4 ms for a firm shot, where the sum for two perfect spheres gives 0.25.
            const double contact = std::min(5.0e-4 * std::pow(2.0 / v, 0.25), 6.6e-4);
            const std::vector<double> d = push(contact, 0.012);
            // The other ball is pushed the other way, a little further off or nearer
            const auto lag = static_cast<std::size_t>(2.0 * kBallRadius * std::cos(0.7 + 0.5 * rng.bip()) / kSoundSpeed * kSampleRate * kFine);
            std::vector<double> both = d;
            for (std::size_t i = lag; i < both.size(); ++i) both[i] -= 0.8 * d[i - lag];
            add(b.samples, coarse(both), 1.0);
            const double det = 1.0 + 0.05 * rng.bip(); // The slate under them
            const Mode m[] = {{215.0 * det, 85.0, 0.030}, {430.0 * det, 130.0, 0.026}, {890.0 * det, 210.0, 0.030}};
            addModes(b.samples, m, 3, 0.0, 1.0);
            break;
        }
        case Sfx::RailThump: {
            alloc(0.22);
            const double k = std::min(1.0, h * fullImpulse(ImpactType::BallCushion) / 1.2), det = 1.0 + 0.05 * rng.bip();
            const Mode m[] = {{98.0 * det, 30.0, 0.22}, {186.0 * det, 40.0, 0.60}, {292.0 * det, 50.0, 1.0},
                              {540.0 * det, 95.0, 0.26 + 0.18 * k}, {930.0 * det, 150.0, 0.10 + 0.14 * k}};
            addModes(b.samples, m, 5, 0.0, 1.0);
            softStart(b.samples, 1.6e-3);
            addBurst(b.samples, rng, 250.0, 2400.0, 0.14 + 0.2 * k, [](double t) { return std::exp(-130.0 * t) * (1.0 - std::exp(-t / 1.6e-3)); });
            break;
        }
        case Sfx::PocketDrop: { // As loud however the ball got there: it falls just as far
            alloc(0.55);
            gain = kRaw;
            const double det = 1.0 + 0.04 * rng.bip();
            const Mode leather[] = {{118.0, 34.0, 0.10}, {235.0, 46.0, 0.14}, {305.0 * det, 60.0, 0.20}, {455.0 * det, 75.0, 0.20}, {615.0 * det, 95.0, 0.20}};
            addModes(b.samples, leather, 5, 0.0, 1.0);
            softStart(b.samples, 1e-3);
            const Mode knock[] = {{1450.0 * det, 520.0, 0.40}, {2300.0 * det, 620.0, 0.45}, {3400.0 * det, 750.0, 0.45}, {5700.0 * det, 1000.0, 0.16}};
            addModes(b.samples, knock, 4, 0.0, 1.0);
            add(b.samples, coarse(push(3.0e-4, 0.02)), 0.75);
            addBurst(b.samples, rng, 700.0, 8000.0, 0.30, [](double t) { return std::exp(-700.0 * t); });
            // It settles against the balls already there: each click softer and sooner than the last
            double t = 0.09 + 0.05 * rng.uni(), gap = 0.055 + 0.03 * rng.uni(), level = 0.42;
            while (gap > 0.0075 && t < 0.5) {
                const std::vector<double> click = coarse(push(4.6e-4 + 1.2e-4 * (1.0 - level), 0.006));
                const auto at = static_cast<std::size_t>(t * kSampleRate);
                for (std::size_t i = 0; i < click.size() && at + i < b.samples.size(); ++i) b.samples[at + i] += static_cast<float>(click[i] * level);
                t += gap * (0.85 + 0.3 * rng.uni());
                gap *= 0.70;
                level *= 0.66;
            }
            break;
        }
        case Sfx::PocketRattle: {
            alloc(0.12);
            const double k = std::min(1.0, h * fullImpulse(ImpactType::BallJaw) / 0.8), det = 1.0 + 0.04 * rng.bip();
            const Mode m[] = {{240.0 * det, 60.0, 0.7}, {620.0 * det, 95.0, 0.4}, {1500.0 * det, 170.0, 0.18 + 0.15 * k}};
            addModes(b.samples, m, 3, 0.0, 1.0);
            add(b.samples, coarse(push(6e-4, 0.02)), 0.5);
            break;
        }
        case Sfx::TableThump: {
            alloc(0.35);
            const Mode m[] = {{74.0, 22.0, 0.7}, {150.0, 30.0, 1.0}, {265.0, 45.0, 0.6}};
            addModes(b.samples, m, 3, 0.0, 1.0);
            softStart(b.samples, 1.5e-3);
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
    if (type >= Sfx::UiTick) {
        float peak = 1e-9f;
        for (float v : b.samples) peak = std::max(peak, std::abs(v));
        gain = 0.55 / peak;
    }
    finish(b.samples, gain);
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

double impactHardness(ImpactType type, double impulse) {
    return type == ImpactType::BallPocketed ? 1.0 : std::clamp(std::abs(impulse) / fullImpulse(type), 0.0, 1.0);
}

double hardnessGain(double hardness) { return std::pow(std::clamp(hardness, 0.0, 1.0), 0.78); }

double mixLevel(Sfx s) {
    // Next to a firm ball-on-ball hit from the same shot, the cue is 5.5 dB down, a cushion 7.5 dB and
    // a pocket 4 dB: the balance of a televised snooker match.
    switch (s) {
        case Sfx::BallClack: return 3.67;
        case Sfx::CueStrike: return 1.018;
        case Sfx::RailThump: return 0.455;
        case Sfx::PocketRattle: return 0.991;
        case Sfx::PocketDrop: return 0.505;
        case Sfx::TableThump: return 0.146;
        default: return 1.1; // The interface
    }
}

StereoGain panLaw(double pan) {
    const double p = std::clamp(pan, -1.0, 1.0);
    const double a = (p + 1.0) * kPi * 0.25;
    return {std::cos(a), std::sin(a)};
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
