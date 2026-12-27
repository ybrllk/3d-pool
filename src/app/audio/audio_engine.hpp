#pragma once

#include "app/audio/mixer.hpp"

#include <raylib.h>

#include <future>
#include <memory>

namespace snooker::audio {

// Plays the mixer through Raylib (miniaudio). Everything is a no-op when there is no sound card
// (headless CI) or sound is off with --no-audio.
class AudioEngine {
public:
    bool init(bool enabled);
    void shutdown();
    bool ready() const { return mixer_ != nullptr; }

    void setMuted(bool m);
    void setVolume(float v);

    void play(const SoundCue& cue);
    void play(Sfx s, double loudness); // The interface's own sounds
    void setRolling(const RollingGain& gain);
    // The room's sounds are made on another thread, the first time one of them is to be heard.
    void setRoom(const RoomLevels& levels, bool wanted);
    void clap(Clapping c, double volume);

private:
    std::future<std::unique_ptr<const RoomSounds>> roomComing_;
    std::unique_ptr<Mixer> mixer_;
    AudioStream stream_{};
    bool deviceOpened_ = false;
    bool roomAsked_ = false;
};

} // namespace snooker::audio
