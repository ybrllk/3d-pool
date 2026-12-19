#pragma once

#include "app/audio/sfx_synth.hpp"

#include <raylib.h>

#include <array>
#include <vector>

namespace snooker::audio {

// Raylib (miniaudio) playback of the procedural SFX bank. Each effect is synthesised at start-up
// in 3 intensity layers x 2 natural variations, with alias voices for polyphony. Everything is a
// no-op when the device is missing (headless CI) or audio is disabled with --no-audio.
class AudioEngine {
public:
    static constexpr int kLayers = 3;
    static constexpr int kVariations = 2;
    static constexpr int kVoices = 4;

    bool init(bool enabled);
    void shutdown();
    bool ready() const { return ready_; }

    void setMuted(bool m) { muted_ = m; }
    bool muted() const { return muted_; }
    void setVolume(float v);

    // gain 0..1 (from impactGain), pan -1 left .. +1 right.
    void play(Sfx s, double gain, double pan = 0.0);
    void playImpact(const ImpactEvent& e, double pan);

private:
    struct Slot {
        Sound base{};
        std::array<Sound, kVoices> voices{};
        bool loaded = false;
    };
    Slot& slot(Sfx s, int layer, int variation);

    std::vector<Slot> slots_;
    std::array<int, kSfxCount> nextVariation_{};
    std::array<int, kSfxCount> nextVoice_{};
    bool deviceOpened_ = false;
    bool ready_ = false;
    bool muted_ = false;
};

} // namespace snooker::audio
