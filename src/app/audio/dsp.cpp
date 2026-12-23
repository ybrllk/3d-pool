#include "app/audio/dsp.hpp"

#include "app/audio/sfx_synth.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace snooker::audio {

namespace {

constexpr double kPi = 3.14159265358979323846;

template <typename T>
std::complex<T> times(std::complex<T> a, std::complex<T> b) { // Without std::complex's checks for infinity
    return {a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real()};
}

// Steady noise is as good as any: every sample even, so its spectrum is flat.
std::vector<double> whiteNoise(Rng& rng, std::size_t n) {
    std::vector<double> x(n);
    for (double& v : x) v = rng.bip();
    return x;
}

} // namespace

template <typename T>
Fft<T>::Fft(std::size_t size) : n_(size), turn_(size / 2), order_(size) {
    for (std::size_t i = 0; i < n_ / 2; ++i) {
        const double a = -2.0 * kPi * static_cast<double>(i) / static_cast<double>(n_);
        turn_[i] = {static_cast<T>(std::cos(a)), static_cast<T>(std::sin(a))};
    }
    for (std::size_t i = 1; i < n_; ++i) order_[i] = (order_[i >> 1] >> 1) | (i & 1 ? static_cast<uint32_t>(n_ >> 1) : 0u);
}

template <typename T>
void Fft<T>::run(std::complex<T>* x, bool inverse) const {
    for (std::size_t i = 0; i < n_; ++i)
        if (i < order_[i]) std::swap(x[i], x[order_[i]]);
    for (std::size_t half = 1; half < n_; half *= 2) {
        const std::size_t step = n_ / (half * 2);
        for (std::size_t base = 0; base < n_; base += half * 2) {
            for (std::size_t k = 0; k < half; ++k) {
                const std::complex<T> w = inverse ? std::conj(turn_[k * step]) : turn_[k * step];
                const std::complex<T> b = times(x[base + k + half], w), a = x[base + k];
                x[base + k] = a + b;
                x[base + k + half] = a - b;
            }
        }
    }
    if (inverse)
        for (std::size_t i = 0; i < n_; ++i) x[i] /= static_cast<T>(n_);
}

template class Fft<float>;
template class Fft<double>;

std::size_t powerOfTwo(std::size_t atLeast) {
    std::size_t n = 1;
    while (n < atLeast) n *= 2;
    return n;
}

const Fft<double>& sharedFft(std::size_t size) {
    thread_local std::map<std::size_t, Fft<double>> made;
    return made.try_emplace(size, size).first->second;
}

std::vector<double> band(const std::vector<double>& x, double f0, double f1) {
    const std::size_t n = powerOfTwo(x.size());
    const Fft<double>& fft = sharedFft(n);
    std::vector<std::complex<double>> s(n);
    std::copy(x.begin(), x.end(), s.begin());
    fft.forward(s.data());
    for (std::size_t i = 0; i < n; ++i) {
        const double f = static_cast<double>(std::min(i, n - i)) * kSampleRate / static_cast<double>(n);
        const double a = f > 0.0 ? f0 * f0 / (f * f) : 0.0, b = f * f / (f1 * f1);
        s[i] *= f > 0.0 ? 1.0 / std::sqrt((1.0 + a * a * a) * (1.0 + b * b * b)) : 0.0;
    }
    fft.inverse(s.data());
    std::vector<double> out(x.size());
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = s[i].real();
    return out;
}

std::vector<double> bandNoise(Rng& rng, std::size_t length, double f0, double f1) { return band(whiteNoise(rng, length), f0, f1); }

RoomEcho roomEcho() {
    constexpr double kSeconds = 0.6, kDecay = 0.47; // The time to fall by 60 dB
    const auto n = static_cast<std::size_t>(kSeconds * kSampleRate);
    RoomEcho out;
    for (int side = 0; side < 2; ++side) {
        Rng rng(50u + static_cast<uint32_t>(side));
        std::vector<double> x = whiteNoise(rng, n);
        for (std::size_t i = 0; i < n; ++i) x[i] *= std::pow(10.0, -3.0 * static_cast<double>(i) / kSampleRate / kDecay);
        const std::vector<double> low = band(x, 90.0, 1400.0), high = band(x, 1400.0, 6500.0);
        std::vector<double> tail(n), early(n);
        double energy = 0.0;
        for (std::size_t i = 0; i < n; ++i) { // The highs die first
            const double t = static_cast<double>(i) / kSampleRate;
            tail[i] = (low[i] + 0.55 * high[i] * std::exp(-5.0 * t)) * (1.0 - std::exp(-std::max(t - 0.011, 0.0) / 0.012));
            energy += tail[i] * tail[i];
        }
        constexpr double kWalls[][2] = {{0.0042, 0.34}, {0.0091, 0.22}, {0.0137, 0.19}, {0.0212, 0.14}, {0.0288, 0.10}};
        for (const auto& w : kWalls)
            early[static_cast<std::size_t>((w[0] + 0.0009 * side * (1.0 + w[0] * 40.0)) * kSampleRate)] = w[0] > 0.01 && side ? -w[1] : w[1];
        early = band(early, 60.0, 7000.0);
        std::vector<float>& to = side ? out.right : out.left;
        to.resize(n);
        for (std::size_t i = 0; i < n; ++i) to[i] = static_cast<float>(0.30 * tail[i] / std::sqrt(energy) + early[i]);
    }
    return out;
}

Reverb::Reverb(const RoomEcho& echo) {
    for (std::size_t a = 0; a < echo.left.size(); a += kBlock) {
        Spectrum s{};
        for (std::size_t i = 0; i < kBlock && a + i < echo.left.size(); ++i) s[i] = {echo.left[a + i], echo.right[a + i]};
        fft_.forward(s.data());
        echo_.push_back(s);
    }
    past_.resize(echo_.size());
    quiet_ = echo_.size() + 1;
}

void Reverb::process(const float* in, float* left, float* right) {
    const bool sound = std::any_of(in, in + kBlock, [](float v) { return v != 0.0f; });
    quiet_ = sound ? 0 : quiet_ + 1;
    if (quiet_ > echo_.size() + 1) return;
    if (quiet_ == echo_.size() + 1) { // Nothing left to ring
        std::fill(past_.begin(), past_.end(), Spectrum{});
        last_.fill(0.0f);
        return;
    }
    Spectrum x{};
    for (std::size_t i = 0; i < kBlock; ++i) {
        x[i] = {last_[i], 0.0f};
        x[i + kBlock] = {in[i], 0.0f};
        last_[i] = in[i];
    }
    fft_.forward(x.data());
    head_ = (head_ + past_.size() - 1) % past_.size();
    past_[head_] = x;
    Spectrum sum{};
    for (std::size_t p = 0; p < echo_.size(); ++p) {
        const Spectrum& a = past_[(head_ + p) % past_.size()];
        const Spectrum& b = echo_[p];
        for (std::size_t i = 0; i < sum.size(); ++i) sum[i] += times(a[i], b[i]);
    }
    fft_.inverse(sum.data());
    for (std::size_t i = 0; i < kBlock; ++i) {
        left[i] += sum[i + kBlock].real();
        right[i] += sum[i + kBlock].imag();
    }
}

void Limiter::process(float& left, float& right) {
    static const double kBack = std::exp(-1.0 / (0.15 * kSampleRate));
    left_[at_] = left;
    right_[at_] = right;
    peak_[at_] = std::max(std::abs(left), std::abs(right));
    const float loudest = *std::max_element(peak_.begin(), peak_.end());
    current_ = std::min(loudest > kTop ? static_cast<double>(kTop) / loudest : 1.0, 1.0 - (1.0 - current_) * kBack);
    sum_ += current_ - gain_[at_];
    gain_[at_] = current_;
    at_ = (at_ + 1) % kLength; // Now the oldest: 2 ms ago
    const double g = std::min(1.0, sum_ / static_cast<double>(kLength));
    left = std::clamp(static_cast<float>(left_[at_] * g), -0.98f, 0.98f);
    right = std::clamp(static_cast<float>(right_[at_] * g), -0.98f, 0.98f);
}

} // namespace snooker::audio
