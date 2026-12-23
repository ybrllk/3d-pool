#pragma once

// The few signal tools the sounds are made with. Pure C++, deterministic.

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace snooker::audio {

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
    double uni() { return (next() >> 8) * (1.0 / 16777216.0); } // [0,1)
    double bip() { return uni() * 2.0 - 1.0; }                  // [-1,1)
};

// In-place FFT of a fixed power-of-two size. The inverse is scaled, so there and back is unity.
template <typename T>
class Fft {
public:
    explicit Fft(std::size_t size);
    std::size_t size() const { return n_; }
    void forward(std::complex<T>* x) const { run(x, false); }
    void inverse(std::complex<T>* x) const { run(x, true); }

private:
    void run(std::complex<T>* x, bool inverse) const;
    std::size_t n_;
    std::vector<std::complex<T>> turn_;
    std::vector<uint32_t> order_;
};
extern template class Fft<float>;
extern template class Fft<double>;

std::size_t powerOfTwo(std::size_t atLeast);
// The transform of that size, made once: the sounds need the same few over and over.
const Fft<double>& sharedFft(std::size_t size);

// x with only f0..f1 Hz left (18 dB per octave outside).
std::vector<double> band(const std::vector<double>& x, double f0, double f1);
// Noise between f0 and f1 Hz. With a power-of-two length it loops without a seam.
std::vector<double> bandNoise(Rng& rng, std::size_t length, double f0, double f1);

// The echo of a quiet, damped hall, left and right.
struct RoomEcho {
    std::vector<float> left, right;
};
RoomEcho roomEcho();

// Adds the echo to a stream of sound, a block at a time, with no delay of its own.
class Reverb {
public:
    static constexpr std::size_t kBlock = 128;

    explicit Reverb(const RoomEcho& echo);
    // Adds the echo of `in` (kBlock samples) to left and right.
    void process(const float* in, float* left, float* right);

private:
    using Spectrum = std::array<std::complex<float>, kBlock * 2>;
    Fft<float> fft_{kBlock * 2};
    std::vector<Spectrum> echo_, past_; // Left in the real part, right in the imaginary part
    std::array<float, kBlock> last_{};
    std::size_t head_ = 0;
    std::size_t quiet_ = 0; // Blocks since there was any sound: past the echo's length there is nothing to do
};

// Turns the sound down just before it would be too loud and back up over 0.15 s, so that a break
// does not distort.
class Limiter {
public:
    static constexpr std::size_t kAhead = 96; // 2 ms
    static constexpr float kTop = 0.92f;

    void process(float& left, float& right);

private:
    static constexpr std::size_t kLength = kAhead + 1;
    std::array<float, kLength> left_{}, right_{}, peak_{};
    std::array<double, kLength> gain_ = filled();
    std::size_t at_ = 0;
    double current_ = 1.0, sum_ = static_cast<double>(kLength);
    static std::array<double, kLength> filled() {
        std::array<double, kLength> a{};
        a.fill(1.0);
        return a;
    }
};

} // namespace snooker::audio
