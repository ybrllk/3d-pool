#pragma once

// Procedural, deterministic sound-effect synthesis (modal sinusoids + shaped noise).
// Pure C++: no audio device needed, so every buffer is unit-tested headless.
// The Raylib audio engine turns these buffers into polyphonic Sounds at start-up.

#include "core/types.hpp"

#include <cstdint>
#include <vector>

namespace snooker::audio {

enum class Sfx : uint8_t {
    CueStrike = 0, // Leather tip on phenolic: soft "tock"
    BallClack,     // Phenolic ball-ball click
    RailThump,     // Ball into the rubber cushion
    PocketDrop,    // Ball falling through the leather pocket into the net
    PocketRattle,  // Jaw rattle (ball hits the pocket point)
    UiTick,
    UiConfirm,
    Countdown,     // Shot-clock warning beep
    Foul,
    Count
};

constexpr int kSfxCount = static_cast<int>(Sfx::Count);
constexpr int kSampleRate = 44100;

const char* sfxName(Sfx s);

struct PcmBuffer {
    int sampleRate = kSampleRate;
    std::vector<float> samples; // Mono, -1..1
    double durationSeconds() const { return static_cast<double>(samples.size()) / sampleRate; }
};

// intensity 0..1 scales loudness and brightness; seed selects a natural variation.
PcmBuffer synthesize(Sfx type, double intensity, uint32_t seed);

// Physics impulse (N*s) -> playback gain 0..1 (perceptual curve, clamped).
double impactGain(ImpactType type, double impulse);
Sfx sfxForImpact(ImpactType type);

struct StereoGain {
    double left = 0.707;
    double right = 0.707;
};
// Constant-power pan law, pan in -1 (left) .. +1 (right).
StereoGain panLaw(double pan);

// Raylib's SetSoundPan uses 0..1 with 1.0 = full LEFT; map our -1 (left) .. +1 (right).
double toRaylibPan(double pan);

std::vector<int16_t> toPcm16(const PcmBuffer& b);

double peakAbs(const PcmBuffer& b);
double rms(const PcmBuffer& b);

} // namespace snooker::audio
