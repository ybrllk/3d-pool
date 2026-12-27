#include "app/audio/room_synth.hpp"

#include "app/audio/dsp.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <map>

namespace snooker::audio {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Two {
    std::vector<double> left, right;
    explicit Two(std::size_t n) : left(n), right(n) {}
};

double hz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

// Everything to the same loudness (RMS over the whole of it), with room for the peaks.
WideSound finished(const Two& x, double level) {
    double energy = 0.0;
    for (std::size_t i = 0; i < x.left.size(); ++i) energy += x.left[i] * x.left[i] + x.right[i] * x.right[i];
    const double k = energy > 0.0 ? level * std::sqrt(static_cast<double>(x.left.size()) * 2.0 / energy) : 0.0;
    WideSound out;
    out.samples.reserve(x.left.size() * 2);
    // Rounded off above 0.7 rather than cut
    const auto fit = [k](double v) {
        v *= k;
        const double a = std::abs(v);
        if (a > 0.7) v = std::copysign(0.7 + 0.28 * std::tanh((a - 0.7) / 0.28), v);
        return static_cast<int16_t>(std::lround(v * 32767.0));
    };
    for (std::size_t i = 0; i < x.left.size(); ++i) {
        out.samples.push_back(fit(x.left[i]));
        out.samples.push_back(fit(x.right[i]));
    }
    return out;
}

// x with a room's echo, going round: the end rings on into the beginning. `rate` samples a second.
std::vector<double> inRoom(const std::vector<double>& x, double decay, double wet, double top, uint32_t seed, double rate) {
    const auto length = static_cast<std::size_t>(decay * rate);
    const std::size_t n = powerOfTwo(length * 2), step = n - length;
    const Fft<double>& fft = sharedFft(n);
    std::vector<std::complex<double>> s(n), e(n);
    Rng rng(seed);
    double energy = 0.0, low = 0.0;
    for (std::size_t i = 0; i < length; ++i) {
        const double t = static_cast<double>(i) / rate;
        // The highs die first
        const double k = 1.0 - std::exp(-2.0 * kPi * top * std::exp(-1.8 * t / decay) / rate);
        low += k * (rng.bip() - low);
        const double v = low * std::pow(10.0, -3.0 * t / decay) * (1.0 - std::exp(-t / 0.018));
        e[i] = v;
        energy += v * v;
    }
    fft.forward(e.data());
    const double k = wet / std::sqrt(energy);
    std::vector<double> out = x;
    for (std::size_t from = 0; from < x.size(); from += step) { // Piece by piece, each with its own ringing
        const std::size_t count = std::min(step, x.size() - from);
        std::fill(s.begin(), s.end(), 0.0);
        std::copy_n(x.begin() + static_cast<std::ptrdiff_t>(from), count, s.begin());
        fft.forward(s.data());
        for (std::size_t i = 0; i < n; ++i) {
            const std::complex<double> a = s[i], b = e[i];
            s[i] = {a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real()};
        }
        fft.inverse(s.data());
        for (std::size_t i = 0; i < count + length; ++i) out[(from + i) % out.size()] += k * s[i].real();
    }
    return out;
}

// One resonance, whose pitch may change as it sounds.
struct Ring {
    double a = 0.0, b = 0.0, k = 0.0, y1 = 0.0, y2 = 0.0;
    void tune(double f, double width, double rate) {
        const double r = std::exp(-kPi * width / rate);
        a = 2.0 * r * std::cos(2.0 * kPi * f / rate);
        b = -r * r;
        k = (1.0 - r) * std::sqrt(1.0 - 2.0 * r * std::cos(4.0 * kPi * f / rate) + r * r);
    }
    double operator()(double x) {
        const double y = k * x + a * y1 + b * y2;
        y2 = y1;
        y1 = y;
        return y;
    }
};

// ------------------------------------------------------------------ voices
constexpr double kVoiceRate = 16000.0; // Far voices have nothing above
constexpr double kVowels[][3] = {{730, 1090, 2440}, {270, 2290, 3010}, {300, 870, 2240}, {530, 1840, 2480}, {570, 840, 2410}, {500, 1500, 2500}, {390, 1990, 2550}, {640, 1190, 2390}};

// One person talking and listening by turns: syllables with no words in them.
void speak(std::vector<double>& to, Rng& rng) {
    const std::size_t n = to.size();
    const bool deep = rng.uni() < 0.6;
    const double pitch = deep ? 92.0 + 48.0 * rng.uni() : 165.0 + 70.0 * rng.uni(), size = deep ? 1.0 : 1.16;
    const double pace = 0.85 + 0.4 * rng.uni(), loud = 0.6 + 0.8 * rng.uni();
    auto at = static_cast<std::size_t>(rng.uni() * static_cast<double>(n));
    std::size_t done = 0;
    const auto samples = [](double s) { return static_cast<std::size_t>(s * kVoiceRate); };
    Ring f[3], hiss;
    double phase = 0.0;
    const double* vowel = kVowels[rng.next() % std::size(kVowels)];
    while (done < n) {
        const int syllables = 3 + static_cast<int>(rng.uni() * 12.0);
        const double phrase = loud * (0.7 + 0.6 * rng.uni());
        for (int s = 0; s < syllables && done < n; ++s) {
            const double through = static_cast<double>(s) / syllables;
            // A consonant: a hiss or just a closed mouth
            const std::size_t shut = samples((0.03 + 0.05 * rng.uni()) / pace);
            const bool hissing = rng.uni() < 0.4;
            hiss.tune(2500.0 + 2800.0 * rng.uni(), 1500.0, kVoiceRate);
            for (std::size_t i = 0; i < shut; ++i, ++done)
                if (hissing) to[(at + done) % n] += 0.22 * phrase * hiss(rng.bip()) * std::sin(kPi * static_cast<double>(i) / static_cast<double>(shut));
            const double* next = kVowels[rng.next() % std::size(kVowels)];
            const bool last = s == syllables - 1, stressed = rng.uni() < 0.35;
            const std::size_t open = samples((stressed ? 0.17 : 0.09) / pace + (last ? 0.12 : 0.0) + 0.05 * rng.uni());
            const double tone = pitch * (1.12 - 0.26 * through) * (stressed ? 1.13 : 1.0) * (0.97 + 0.06 * rng.uni());
            const double force = phrase * (stressed ? 1.25 : 0.85) * (1.0 - 0.35 * through);
            for (std::size_t i = 0; i < open; ++i, ++done) {
                const double t = static_cast<double>(i) / static_cast<double>(open);
                if (i % 32 == 0) {
                    const double glide = std::min(t * 2.5, 1.0);
                    for (int k = 0; k < 3; ++k) f[k].tune((vowel[k] + (next[k] - vowel[k]) * glide) * size, 70.0 + 45.0 * k, kVoiceRate);
                }
                phase += tone * (1.0 - 0.10 * t) / kVoiceRate;
                if (phase >= 1.0) phase -= 1.0;
                // The vocal folds: open slowly, shut at once
                const double air = phase < 0.6 ? 0.5 - 0.5 * std::cos(kPi * phase / 0.6) : phase < 0.72 ? std::cos(0.5 * kPi * (phase - 0.6) / 0.12) : 0.0;
                const double push = air - 0.36 + 0.02 * rng.bip();
                const double shape = std::min({t * 6.0, 1.0, (1.0 - t) * 4.0});
                to[(at + done) % n] += force * shape * (f[0](push) + 2.4 * f[1](push) + 2.0 * f[2](push));
            }
            vowel = next;
        }
        done += samples(0.4 + 3.4 * rng.uni() * rng.uni()); // The others' turn
    }
}

// ------------------------------------------------------------------ clapping
struct Hands {
    double tone = 0.0, width = 0.0, second = 0.0, loud = 0.0, pan = 0.0, rate = 0.0;
};

void clap(Two& to, const Hands& h, double when, double force, Rng& rng) {
    const auto at = static_cast<std::size_t>(when * kSampleRate);
    const std::size_t length = kSampleRate * 22 / 1000;
    Ring low, high;
    const double tone = h.tone * (0.94 + 0.12 * rng.uni());
    low.tune(tone, h.width, kSampleRate);
    high.tune(tone * h.second, h.width * 2.6, kSampleRate);
    const StereoGain p = panLaw(h.pan);
    const double fade = 0.0011 + 0.0011 * rng.uni();
    for (std::size_t i = 0; i < length && at + i < to.left.size(); ++i) {
        const double t = static_cast<double>(i) / kSampleRate;
        const double hit = rng.bip() * std::exp(-t / fade) * std::min(1.0, t / 0.00015);
        const double v = force * h.loud * (low(hit) + 0.5 * high(hit) + 0.03 * hit);
        to.left[at + i] += v * p.left;
        to.right[at + i] += v * p.right;
    }
}

// ------------------------------------------------------------------ music
// A tone takes millions of these; near enough from a table.
double wave(double phase) { // sin
    static const std::array<double, 4098> table = [] {
        std::array<double, 4098> t{};
        for (std::size_t i = 0; i < t.size(); ++i) t[i] = std::sin(2.0 * kPi * static_cast<double>(i) / 4096.0);
        return t;
    }();
    double x = phase * (4096.0 / (2.0 * kPi));
    x -= std::floor(x / 4096.0) * 4096.0;
    const auto i = static_cast<std::size_t>(x);
    return table[i] + (table[i + 1] - table[i]) * (x - static_cast<double>(i));
}
double fall(double x) { // exp(-x) for x >= 0
    static const std::array<double, 4098> table = [] {
        std::array<double, 4098> t{};
        for (std::size_t i = 0; i < t.size(); ++i) t[i] = std::exp(-static_cast<double>(i) / 256.0);
        return t;
    }();
    if (x >= 15.9) return 0.0;
    const double at = x * 256.0;
    const auto i = static_cast<std::size_t>(at);
    return table[i] + (table[i + 1] - table[i]) * (at - static_cast<double>(i));
}
double four(double x) { return x * x * x * x; }

// Notes go round: what rings past the end is heard at the beginning.
class Band {
public:
    explicit Band(double seconds) : n_(static_cast<std::size_t>(std::lround(seconds * kSampleRate))), out_(n_) {}

    // An electric piano: a bell-like start on a round tone.
    void keys(double when, double note, double length, double force, double pan) {
        const double f = hz(note), bright = force * std::clamp(1.4 - (note - 48.0) / 48.0, 0.3, 1.4);
        add(when, length + 0.35, pan, [=](double t) {
            const double held = t < length ? 1.0 : fall((t - length) / 0.09);
            const double w = 2.0 * kPi * f * t;
            const double body = wave(w + bright * 1.3 * fall(t / 0.5) * wave(w)) * fall(t / 1.5);
            const double bell = 0.16 * bright * wave(w + 0.6 * wave(w * 14.0) * fall(t / 0.05)) * fall(t / 0.18);
            return force * held * std::min(1.0, t / 0.003) * (body + bell);
        });
    }
    void bass(double when, double note, double length, double force) {
        const double f = hz(note);
        add(when, length + 0.1, 0.0, [=](double t) {
            const double held = t < length ? 1.0 : fall((t - length) / 0.03), w = 2.0 * kPi * f * t * (1.0 + 0.004 * fall(t / 0.04));
            return force * held * std::min(1.0, t / 0.006) *
                   (wave(w) * fall(t / 0.9) + 0.45 * wave(2.0 * w) * fall(t / 0.35) + 0.18 * wave(3.0 * w) * fall(t / 0.16) + 0.08 * wave(5.0 * w) * fall(t / 0.05));
        });
    }
    // A vibraphone, for the tune
    void bars(double when, double note, double length, double force) {
        const double f = hz(note);
        add(when, length + 1.0, 0.22, [=](double t) {
            const double held = t < length ? 1.0 : fall((t - length) / 0.25), w = 2.0 * kPi * f * t;
            return force * held * std::min(1.0, t / 0.002) * (1.0 + 0.16 * wave(2.0 * kPi * 5.2 * t)) *
                   (wave(w) * fall(t / 1.1) + 0.22 * wave(4.0 * w) * fall(t / 0.22) + 0.05 * wave(10.0 * w) * fall(t / 0.04));
        });
    }
    // Brass from a synthesiser: many teeth, a filter that opens and shuts
    void brass(double when, double note, double length, double force, double pan) {
        const double f = hz(note);
        add(when, length + 0.25, pan, [=](double t) {
            const double held = t < length ? 1.0 : fall((t - length) / 0.06);
            const double open = 700.0 + 3600.0 * std::min(1.0, t / 0.03) * fall(t / 0.35);
            double v = 0.0;
            for (const double detune : {0.9965, 1.0, 1.0038})
                for (int h = 1; h <= 18 && h * f < 9000.0; ++h) v += wave(2.0 * kPi * f * detune * h * t + h * detune * 7.0) / h / (1.0 + four(h * f / open));
            return force * 0.33 * held * std::min(1.0, t / 0.008) * v;
        });
    }
    void drum(double when, double from, double to, double fade, double force) {
        add(when, fade * 6.0, 0.0, [=](double t) { return force * wave(2.0 * kPi * (to * t + (from - to) * 0.03 * (1.0 - fall(t / 0.03)))) * fall(t / fade) * std::min(1.0, t / 0.001); });
    }
    // Brushes, cymbals and claps: noise of a colour
    void noise(double when, double f0, double f1, double rise, double fade, double force, double pan) {
        std::vector<double>& x = colour_[{f0, f1}];
        if (x.empty()) x = bandNoise(rng_, 1u << 16, f0, f1);
        const std::size_t from = rng_.next() % x.size();
        add(when, std::min(0.66, rise + fade * 6.0), pan, [&](double t) {
            return force * x[(from + static_cast<std::size_t>(t * kSampleRate)) % x.size()] * std::min(1.0, t / rise) * fall(std::max(t - rise, 0.0) / fade);
        });
    }

    double off(double most) { return most * rng_.bip(); } // Nobody plays exactly on the beat

    WideSound done(double decay, double wet) {
        Two x(0);
        x.left = inRoom(out_.left, decay, wet, 4200.0, 90, kSampleRate);
        x.right = inRoom(out_.right, decay, wet, 4200.0, 91, kSampleRate);
        return finished(x, 0.12);
    }

private:
    template <typename Tone> void add(double when, double length, double pan, const Tone& tone) {
        const StereoGain p = panLaw(pan);
        const auto count = static_cast<std::size_t>(length * kSampleRate);
        const auto at = static_cast<std::size_t>(std::lround(when * kSampleRate) + static_cast<long>(n_)) % n_;
        for (std::size_t i = 0; i < count; ++i) {
            const double v = tone(static_cast<double>(i) / kSampleRate);
            out_.left[(at + i) % n_] += v * p.left;
            out_.right[(at + i) % n_] += v * p.right;
        }
    }
    std::size_t n_;
    Two out_;
    Rng rng_{4242};
    std::map<std::pair<double, double>, std::vector<double>> colour_; // Noise already made
};

} // namespace

WideSound roomAir() {
    constexpr std::size_t n = 1u << 18;
    Rng rng(31);
    Two x(n);
    for (auto* side : {&x.left, &x.right}) {
        const std::vector<double> low = bandNoise(rng, n, 45.0, 160.0), mid = bandNoise(rng, n, 200.0, 900.0);
        const auto even = [](const std::vector<double>& v) {
            double e = 0.0;
            for (double s : v) e += s * s;
            return 1.0 / std::sqrt(e / static_cast<double>(v.size()));
        };
        const double a = even(low), b = even(mid);
        for (std::size_t i = 0; i < n; ++i) (*side)[i] = a * low[i] + 0.45 * b * mid[i];
    }
    return finished(x, 0.12);
}

WideSound voices(int people, bool hall) {
    constexpr std::size_t n = 1u << 18; // 16 s
    Rng rng(hall ? 501u : 77u);
    // Nobody sits exactly left or right: a handful of places round the room
    constexpr int kPlaces = 5;
    std::array<std::vector<double>, kPlaces> place;
    for (auto& p : place) p.resize(n);
    for (int i = 0; i < people; ++i) speak(place[static_cast<std::size_t>(i % kPlaces)], rng);
    Two mixed(n);
    for (int p = 0; p < kPlaces; ++p) {
        const StereoGain g = panLaw(-0.9 + 1.8 * p / (kPlaces - 1));
        for (std::size_t i = 0; i < n; ++i) {
            mixed.left[i] += place[static_cast<std::size_t>(p)][i] * g.left;
            mixed.right[i] += place[static_cast<std::size_t>(p)][i] * g.right;
        }
    }
    Two x(n * 3);
    uint32_t seed = 11;
    for (auto [from, to] : {std::pair{&mixed.left, &x.left}, std::pair{&mixed.right, &x.right}}) {
        // band() reckons at the full rate
        const std::vector<double> far = band(*from, 180.0 * 3.0, (hall ? 2000.0 : 3800.0) * 3.0);
        const std::vector<double> v = inRoom(far, hall ? 1.5 : 0.7, hall ? 1.5 : 0.8, hall ? 2200.0 : 3200.0, seed++, kVoiceRate);
        for (std::size_t i = 0; i < n; ++i) { // Three times the samples, along a smooth curve
            const double a = v[(i + n - 1) % n], b = v[i], c = v[(i + 1) % n], d = v[(i + 2) % n];
            for (std::size_t k = 0; k < 3; ++k) {
                const double t = static_cast<double>(k) / 3.0;
                (*to)[i * 3 + k] = b + 0.5 * t * (c - a + t * (2.0 * a - 5.0 * b + 4.0 * c - d + t * (3.0 * (b - c) + d - a)));
            }
        }
    }
    return finished(x, 0.12);
}

WideSound applause(int people, double seconds, bool hall, uint32_t seed) {
    Rng rng(seed);
    const double decay = hall ? 1.5 : 0.6, whole = seconds * 1.55 + decay;
    Two dry(static_cast<std::size_t>(whole * kSampleRate));
    for (int i = 0; i < people; ++i) {
        Hands h;
        h.tone = 750.0 * std::pow(2.9, rng.uni()); // Cupped hands are low, flat ones high
        h.width = h.tone * (0.25 + 0.35 * rng.uni());
        h.second = 2.1 + 0.9 * rng.uni();
        h.loud = 0.25 + 0.75 * std::pow(rng.uni(), 2.0); // Most sit far away
        h.pan = rng.bip();
        h.rate = 3.2 + 1.5 * rng.uni();
        const double starts = 0.05 + 0.5 * -std::log(1.0 - 0.97 * rng.uni()) * (hall ? 0.55 : 0.8);
        const double stops = std::min(whole - decay, starts + seconds * (0.45 + 0.75 * rng.uni()));
        double t = starts, swing = 0.0;
        while (t < stops) {
            const double left = stops - t;
            clap(dry, h, t, std::min({1.0, 0.45 + (t - starts) * 1.5, 0.3 + left * 0.7}) * (0.8 + 0.4 * rng.uni()), rng);
            swing = 0.7 * swing + 0.3 * rng.bip();
            t += (1.0 + 0.16 * swing + 0.05 * rng.bip()) / h.rate * (left < 0.8 ? 1.12 : 1.0);
        }
    }
    Two x(dry.left.size());
    for (auto* side : {&dry.left, &dry.right}) *side = band(*side, 420.0, 9000.0); // Hands have no deep notes
    x.left = inRoom(dry.left, decay, hall ? 0.9 : 0.35, hall ? 5200.0 : 6500.0, seed + 1, kSampleRate);
    x.right = inRoom(dry.right, decay, hall ? 0.9 : 0.35, hall ? 5200.0 : 6500.0, seed + 2, kSampleRate);
    const auto fade = static_cast<std::size_t>(0.25 * kSampleRate);
    for (std::size_t i = 0; i < fade; ++i)
        for (auto* side : {&x.left, &x.right}) (*side)[side->size() - 1 - i] *= static_cast<double>(i) / static_cast<double>(fade);
    return finished(x, people < 20 ? 0.045 : 0.10); // A few pairs of hands are all peaks
}

WideSound clubMusic() {
    constexpr double kBeat = 60.0 / 88.0, kBar = kBeat * 4.0;
    constexpr int kBars = 32;
    struct Chord {
        int root;
        std::array<int, 4> keys; // Without the root: the bass has it
    };
    static constexpr Chord F{41, {57, 60, 64, 67}}, Dm{38, {53, 57, 60, 64}}, Gm{43, {58, 62, 65, 69}}, C{36, {58, 62, 64, 69}}, Am{45, {55, 60, 64, 67}}, D{38, {54, 60, 63, 69}},
        Bb{46, {57, 62, 65, 69}}, Eb{39, {55, 61, 65, 67}};
    // Two chords a bar, sixteen bars, twice
    static constexpr std::array<const Chord*, 32> song = {&F, &F, &Dm, &Dm, &Gm, &Gm, &C, &C, &Am, &Am, &D, &D, &Gm, &Gm, &C, &C,
                                                          &Bb, &Bb, &Eb, &Eb, &Am, &Am, &D, &D, &Gm, &Gm, &C, &C, &F, &Dm, &Gm, &C};
    struct Note {
        double beat;
        int note;
        double length;
    };
    // The tune, over the first sixteen bars; the piano has the next sixteen to itself, with an answer now and then
    static constexpr Note tune[] = {
        {0.0, 72, 1.4},  {1.5, 69, 0.5},  {2.0, 67, 0.5},  {2.5, 69, 2.2},                      // F
        {5.5, 65, 0.5},  {6.0, 67, 0.5},  {6.5, 69, 0.5},  {7.0, 72, 0.9},                      // Dm
        {8.0, 74, 1.4},  {9.5, 72, 0.5},  {10.0, 70, 0.5}, {10.5, 69, 2.0},                     // Gm
        {13.5, 67, 0.5}, {14.0, 69, 0.5}, {14.5, 70, 0.5}, {15.0, 69, 0.9},                     // C
        {16.0, 76, 1.4}, {17.5, 72, 0.5}, {18.0, 71, 0.5}, {18.5, 72, 2.2},                     // Am
        {21.5, 69, 0.5}, {22.0, 72, 0.5}, {22.5, 75, 0.5}, {23.0, 74, 0.9},                     // D
        {24.0, 74, 2.4}, {26.5, 70, 0.5}, {27.0, 69, 0.9}, {28.0, 67, 3.0},                     // Gm C
        {32.0, 74, 1.4}, {33.5, 77, 0.5}, {34.0, 76, 0.5}, {34.5, 74, 2.0},                     // Bb
        {37.5, 73, 0.5}, {38.0, 74, 0.5}, {38.5, 73, 0.5}, {39.0, 70, 0.9},                     // Eb
        {40.0, 72, 1.4}, {41.5, 71, 0.5}, {42.0, 72, 0.5}, {42.5, 76, 2.0},                     // Am
        {45.5, 75, 0.5}, {46.0, 74, 0.5}, {46.5, 72, 0.5}, {47.0, 69, 0.9},                     // D
        {48.0, 70, 1.4}, {49.5, 69, 0.5}, {50.0, 67, 0.5}, {50.5, 65, 1.4}, {52.0, 64, 0.9}, {53.0, 67, 0.9}, {54.0, 69, 1.9}, // Gm C
        {56.0, 65, 5.0},                                                                          // F, home
        {78.5, 72, 0.5}, {79.0, 74, 2.0}, {94.5, 69, 0.5}, {95.0, 72, 2.4}, {110.5, 74, 0.5}, {111.0, 72, 0.5}, {111.5, 69, 2.4}, {124.5, 67, 0.5}, {125.0, 69, 0.5}, {125.5, 70, 2.0}};
    Band band(kBar * kBars);
    // Off-beats come late, as jazz is played
    const auto at = [&](double beat) {
        const double whole = std::floor(beat), part = beat - whole;
        return (whole + (part > 0.45 ? part + 0.13 : part)) * kBeat;
    };
    Rng rng(8);
    for (const Note& n : tune) band.bars(at(n.beat) + 0.02 + band.off(0.012), n.note, n.length * kBeat, 0.30 + 0.06 * rng.uni());
    for (int bar = 0; bar < kBars; ++bar) {
        const double start = bar * 4.0;
        const Chord &one = *song[static_cast<std::size_t>(bar % 16 * 2)], &two = *song[static_cast<std::size_t>(bar % 16 * 2 + 1)];
        const Chord& next = *song[static_cast<std::size_t>((bar + 1) % 16 * 2)];
        // The piano: a few rhythms, never the same one twice running
        static constexpr double rhythm[][3] = {{0.0, 1.5, -1.0}, {0.5, 2.0, -1.0}, {0.0, 2.5, -1.0}, {1.0, 2.5, 3.5}, {0.0, 1.5, 3.0}};
        const auto& r = rhythm[static_cast<std::size_t>((bar * 3 + bar / 4) % 5)];
        for (const double beat : r) {
            if (beat < 0.0) continue;
            const Chord& c = beat < 2.0 ? one : two;
            const double length = (beat == 0.0 || beat == 2.5 ? 1.3 : 0.45) * kBeat, force = 0.115 + 0.03 * rng.uni() + (bar >= 16 ? 0.02 : 0.0);
            for (std::size_t k = 0; k < c.keys.size(); ++k) band.keys(at(start + beat) + 0.006 * static_cast<double>(k) + band.off(0.008), c.keys[k], length, force, -0.35 + 0.15 * static_cast<double>(k));
        }
        // The bass walks: root, a note of the chord, the next root's neighbour
        const int up = one.keys[1] - 12, turn = next.root + (next.root > two.root ? -1 : 1);
        const std::array<int, 4> walk = &one == &two ? std::array<int, 4>{one.root, one.root + 7, up > 52 ? up - 12 : up, turn} : std::array<int, 4>{one.root, one.root + 7, two.root, turn};
        for (int b = 0; b < 4; ++b) band.bass(at(start + b) + band.off(0.008), walk[static_cast<std::size_t>(b)], 0.86 * kBeat, 0.34 + 0.04 * rng.uni());
        // Brushes go round on the drum, a cymbal keeps time, the pedal shuts on two and four
        for (int b = 0; b < 4; ++b) {
            band.noise(at(start + b) + band.off(0.006), 900.0, 6500.0, 0.10, 0.10, 0.020, -0.1);
            band.noise(at(start + b) + band.off(0.004), 5200.0, 12000.0, 0.002, 0.10, b % 2 ? 0.018 : 0.026, 0.4);
            if (b % 2) {
                band.noise(at(start + b + 0.5) + band.off(0.005), 5200.0, 12000.0, 0.002, 0.07, 0.014, 0.4);
                band.noise(at(start + b) + band.off(0.004), 6500.0, 11000.0, 0.001, 0.018, 0.035, 0.15);
            }
        }
        band.drum(at(start) + band.off(0.004), 95.0, 52.0, 0.09, 0.10);
    }
    return band.done(1.1, 0.35);
}

WideSound walkOnMusic() {
    constexpr double kBeat = 60.0 / 112.0, kBar = kBeat * 4.0;
    constexpr int kBars = 8;
    // Four chords that climb home: a short tune in brass over drums and a driving bass
    static constexpr std::array<std::array<int, 4>, 4> chords = {{{40, 55, 59, 64}, {36, 55, 60, 64}, {43, 55, 59, 62}, {38, 54, 57, 62}}};
    struct Note {
        double beat;
        int note;
        double length;
    };
    static constexpr Note tune[] = {{0.0, 71, 0.7},  {0.75, 76, 0.7}, {1.5, 78, 0.45}, {2.0, 79, 1.7}, {4.0, 79, 0.7},  {4.75, 78, 0.7}, {5.5, 76, 0.45}, {6.0, 72, 1.7},
                                    {8.0, 74, 0.7},  {8.75, 79, 0.7}, {9.5, 81, 0.45}, {10.0, 83, 1.7}, {12.0, 81, 0.7}, {12.75, 79, 0.7}, {13.5, 78, 0.45}, {14.0, 74, 1.7},
                                    {16.0, 71, 0.7}, {16.75, 76, 0.7}, {17.5, 78, 0.45}, {18.0, 79, 1.7}, {20.0, 84, 0.7}, {20.75, 83, 0.7}, {21.5, 79, 0.45}, {22.0, 76, 1.7},
                                    {24.0, 83, 1.4}, {25.5, 81, 0.45}, {26.0, 79, 1.7}, {28.0, 78, 0.9}, {29.0, 79, 0.9}, {30.0, 81, 1.8}};
    Band band(kBar * kBars);
    for (const Note& n : tune) {
        band.brass(n.beat * kBeat, n.note, n.length * kBeat, 0.20, 0.12);
        band.brass(n.beat * kBeat + 0.004, n.note - 12, n.length * kBeat, 0.10, -0.12);
    }
    for (int bar = 0; bar < kBars; ++bar) {
        const auto& c = chords[static_cast<std::size_t>(bar % 4)];
        const double start = bar * 4.0;
        for (const double beat : {0.0, 1.5, 2.0, 3.5})
            for (std::size_t k = 1; k < c.size(); ++k) band.brass((start + beat) * kBeat, c[k], 0.4 * kBeat, 0.055, -0.5 + 0.35 * static_cast<double>(k));
        for (int e = 0; e < 8; ++e) band.bass((start + e * 0.5) * kBeat, c[0] + (e % 4 == 3 ? 12 : 0), 0.42 * kBeat, 0.30);
        for (int b = 0; b < 4; ++b) {
            band.drum((start + b) * kBeat, 150.0, 48.0, 0.11, 0.55);
            for (const double e : {0.0, 0.25, 0.5, 0.75}) band.noise((start + b + e) * kBeat, 7000.0, 13000.0, 0.001, e == 0.5 ? 0.05 : 0.018, e == 0.5 ? 0.05 : 0.03, 0.3);
            if (b % 2)
                for (const double late : {0.0, 0.011, 0.019}) band.noise((start + b) * kBeat + late, 900.0, 5200.0, 0.001, 0.055, 0.12, -0.1);
        }
        if (bar == 0) band.noise(start * kBeat, 3500.0, 14000.0, 0.001, 0.11, 0.12, 0.0);
        if (bar % 4 == 3)
            for (const double b : {3.0, 3.25, 3.5, 3.75}) band.drum((start + b) * kBeat, 260.0 - 40.0 * (b - 3.0) * 4.0, 110.0, 0.10, 0.28);
    }
    return band.done(1.4, 0.30);
}

RoomSounds makeRoomSounds() {
    RoomSounds out;
    auto club = std::async(std::launch::async, [] { return voices(9, false); });
    auto hall = std::async(std::launch::async, [] { return voices(40, true); });
    auto music = std::async(std::launch::async, clubMusic);
    out.air = roomAir();
    out.walkOn = walkOnMusic();
    struct Plan {
        int people;
        double seconds;
        bool hall;
    };
    constexpr std::array<Plan, kClappings> plans = {{{7, 1.8, false}, {90, 2.0, true}, {190, 3.4, true}, {260, 7.0, true}}};
    for (std::size_t c = 0; c < plans.size(); ++c)
        for (std::size_t take = 0; take < 2; ++take) out.claps[c][take] = applause(plans[c].people, plans[c].seconds, plans[c].hall, static_cast<uint32_t>(100 + 10 * c + take * 5));
    out.club = club.get();
    out.hall = hall.get();
    out.music = music.get();
    return out;
}

} // namespace snooker::audio
