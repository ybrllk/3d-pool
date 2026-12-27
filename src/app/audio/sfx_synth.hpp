#pragma once

// Every sound is made here, from what makes it in real life: two hard balls pushing apart, a leather
// tip, rubber, a pocket. Cue, balls and pockets are tuned to a real table by measuring it; nothing is a
// recording. Deterministic, and needs no sound card.

#include "core/types.hpp"

#include <cstdint>
#include <vector>

namespace snooker::audio {

enum class Sfx : uint8_t {
    CueStrike = 0, // Leather tip on the ball: a short "tock"
    BallClack,     // Ball on ball: shorter and sharper the harder the hit
    RailThump,     // Ball into the rubber cushion
    PocketDrop,    // Ball knocking into the pocket, then settling against the others
    PocketRattle,  // Ball off the jaw of a pocket
    TableThump,    // The table under a hard break
    UiTick,
    UiConfirm,
    Countdown,     // Shot-clock warning beep
    Foul,
    Count
};

constexpr int kSfxCount = static_cast<int>(Sfx::Count);
constexpr int kSampleRate = 48000;

const char* sfxName(Sfx s);

struct PcmBuffer {
    int sampleRate = kSampleRate;
    std::vector<float> samples; // Mono, -1..1
    double durationSeconds() const { return static_cast<double>(samples.size()) / sampleRate; }
};

// hardness 0..1 sets the loudness and the tone; seed selects a natural variation.
PcmBuffer synthesize(Sfx type, double hardness, uint32_t seed);

// Physics impulse (N*s) -> hardness 0..1, where 1 is about as hard as that kind of hit gets.
double impactHardness(ImpactType type, double impulse);
// How loud a hit of that hardness is, next to the hardest one.
double hardnessGain(double hardness);
// The balance: how loud each kind of sound is in the mix.
double mixLevel(Sfx s);
Sfx sfxForImpact(ImpactType type);

struct StereoGain {
    double left = 0.707;
    double right = 0.707;
};
// Constant-power pan law, pan in -1 (left) .. +1 (right).
StereoGain panLaw(double pan);

double peakAbs(const PcmBuffer& b);
double rms(const PcmBuffer& b);

} // namespace snooker::audio
