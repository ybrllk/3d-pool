#include "app/audio/audio_engine.hpp"

#include <algorithm>
#include <chrono>

namespace snooker::audio {

namespace {

Mixer* playing = nullptr; // Raylib's callback has no room for a pointer of ours

void feed(void* buffer, unsigned int frames) { playing->render(static_cast<float*>(buffer), frames); }

} // namespace

bool AudioEngine::init(bool enabled) {
    if (!enabled) return false;
    InitAudioDevice();
    deviceOpened_ = IsAudioDeviceReady();
    if (!deviceOpened_) return false;
    stream_ = LoadAudioStream(kSampleRate, 32, 2);
    if (!IsAudioStreamValid(stream_)) return false;
    mixer_ = std::make_unique<Mixer>();
    playing = mixer_.get();
    SetAudioStreamCallback(stream_, feed);
    SetAudioStreamVolume(stream_, 1.0f / 0.6875f); // Raylib turns a centred stereo stream down by this much
    PlayAudioStream(stream_);
    return true;
}

void AudioEngine::shutdown() {
    if (IsAudioStreamValid(stream_)) UnloadAudioStream(stream_); // The callback is over once this returns
    stream_ = {};
    playing = nullptr;
    mixer_.reset();
    if (deviceOpened_) CloseAudioDevice();
    deviceOpened_ = false;
}

void AudioEngine::setMuted(bool m) {
    if (mixer_) mixer_->setMuted(m);
}

void AudioEngine::setVolume(float v) {
    if (deviceOpened_) SetMasterVolume(std::clamp(v, 0.0f, 1.0f));
}

void AudioEngine::play(const SoundCue& cue) {
    if (mixer_) mixer_->play(cue);
}

void AudioEngine::play(Sfx s, double loudness) { play(SoundCue{s, loudness, 0.0, 0.0, 0.0}); }

void AudioEngine::setRolling(const RollingGain& gain) {
    if (mixer_) mixer_->setRolling(gain);
}

void AudioEngine::setRoom(const RoomLevels& levels, bool wanted) {
    if (!mixer_) return;
    if (wanted && !roomAsked_) {
        roomAsked_ = true;
        roomComing_ = std::async(std::launch::async, [] { return std::unique_ptr<const RoomSounds>(std::make_unique<RoomSounds>(makeRoomSounds())); });
    }
    if (roomComing_.valid() && roomComing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) mixer_->setRoomSounds(roomComing_.get());
    mixer_->setRoom(levels);
}

void AudioEngine::clap(Clapping c, double volume) {
    if (mixer_) mixer_->clap(c, volume);
}

} // namespace snooker::audio
