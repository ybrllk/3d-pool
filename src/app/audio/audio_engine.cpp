#include "app/audio/audio_engine.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::audio {

namespace {
constexpr double kLayerIntensity[AudioEngine::kLayers] = {0.30, 0.65, 1.0};
} // namespace

AudioEngine::Slot& AudioEngine::slot(Sfx s, int layer, int variation) {
    const int idx = (static_cast<int>(s) * kLayers + layer) * kVariations + variation;
    return slots_[static_cast<std::size_t>(idx)];
}

bool AudioEngine::init(bool enabled) {
    ready_ = false;
    if (!enabled) return false;
    InitAudioDevice();
    deviceOpened_ = IsAudioDeviceReady();
    if (!deviceOpened_) return false;

    slots_.assign(static_cast<std::size_t>(kSfxCount * kLayers * kVariations), Slot{});
    for (int t = 0; t < kSfxCount; ++t) {
        for (int l = 0; l < kLayers; ++l) {
            for (int v = 0; v < kVariations; ++v) {
                const PcmBuffer pcm = synthesize(static_cast<Sfx>(t), kLayerIntensity[l], static_cast<uint32_t>(1 + v * 7 + l * 31));
                std::vector<int16_t> data = toPcm16(pcm);
                Wave w{};
                w.frameCount = static_cast<unsigned int>(data.size());
                w.sampleRate = static_cast<unsigned int>(pcm.sampleRate);
                w.sampleSize = 16;
                w.channels = 1;
                w.data = data.data();
                Slot& s = slot(static_cast<Sfx>(t), l, v);
                s.base = LoadSoundFromWave(w); // Copies the samples into the audio buffer
                if (!IsSoundValid(s.base)) continue;
                for (auto& voice : s.voices) voice = LoadSoundAlias(s.base);
                s.loaded = true;
            }
        }
    }
    ready_ = true;
    return true;
}

void AudioEngine::shutdown() {
    for (auto& s : slots_) {
        if (!s.loaded) continue;
        for (auto& v : s.voices) UnloadSoundAlias(v);
        UnloadSound(s.base);
        s.loaded = false;
    }
    slots_.clear();
    if (deviceOpened_) CloseAudioDevice();
    deviceOpened_ = false;
    ready_ = false;
}

void AudioEngine::setVolume(float v) {
    if (deviceOpened_) SetMasterVolume(std::clamp(v, 0.0f, 1.0f));
}

void AudioEngine::play(Sfx s, double gain, double pan) {
    if (!ready_ || muted_ || gain <= 0.01) return;
    const int t = static_cast<int>(s);
    const int layer = gain < 0.4 ? 0 : (gain < 0.75 ? 1 : 2);
    const int var = nextVariation_[static_cast<std::size_t>(t)];
    nextVariation_[static_cast<std::size_t>(t)] = (var + 1) % kVariations;
    Slot& sl = slot(s, layer, var);
    if (!sl.loaded) return;
    int& vi = nextVoice_[static_cast<std::size_t>(t)];
    Sound& voice = sl.voices[static_cast<std::size_t>(vi)];
    vi = (vi + 1) % kVoices;
    // The layer already carries most of the loudness; trim within the layer.
    const double layerTop = layer == 0 ? 0.4 : (layer == 1 ? 0.75 : 1.0);
    SetSoundVolume(voice, static_cast<float>(std::clamp(0.35 + 0.65 * gain / layerTop, 0.0, 1.0)));
    SetSoundPan(voice, static_cast<float>(toRaylibPan(pan)));
    SetSoundPitch(voice, 1.0f);
    PlaySound(voice);
}

void AudioEngine::playImpact(const ImpactEvent& e, double pan) {
    play(sfxForImpact(e.type), impactGain(e.type, e.impulse), pan);
}

} // namespace snooker::audio
