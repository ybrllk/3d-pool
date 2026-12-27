#pragma once

// Everything the player hears, mixed: impacts at their exact moment, balls rolling, the room's echo
// and a limiter. Pure C++, so whole shots are unit-tested headless; audio_engine only plays it.
//
// play() and the setters belong to the game's thread and render() to the sound card's. They share
// nothing but a queue and a few atomics, so neither ever waits.

#include "app/audio/dsp.hpp"
#include "app/audio/room_synth.hpp"
#include "app/audio/sfx_synth.hpp"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace snooker::audio {

struct SoundCue {
    Sfx sfx = Sfx::UiTick;
    double hardness = 1.0; // 0..1: how hard the hit was
    double pan = 0.0;      // -1 left .. +1 right
    double echo = 0.0;     // How much of it reaches the room
    double delay = 0.0;    // s from now
};

struct ImpactCues {
    std::array<SoundCue, 2> cue{};
    int count = 0;
};
// The sounds of one impact of a shot. Balls that touch are all hit in the same instant, so the sound
// runs through the rack; a hard break also shakes the table.
ImpactCues cuesFor(const std::vector<ImpactEvent>& shot, std::size_t i, double pan);

struct RollingBall {
    double speed = 0.0; // m/s
    double pan = 0.0;
};
struct RollingGain {
    double lowLeft = 0.0, lowRight = 0.0, highLeft = 0.0, highRight = 0.0;
};
// Many balls add up as separate noises do; slow ones only rumble.
void addRolling(RollingGain& to, const RollingBall& ball); // Adds the squares; take rollingLevel() at the end
RollingGain rollingLevel(const RollingGain& squares);

// How loud each of the room's sounds is now.
struct RoomLevels {
    float air = 0.0f, club = 0.0f, hall = 0.0f, music = 0.0f, walkOn = 0.0f;
};
// How loud that clapping is in the mix.
double clapLevel(Clapping c);

class Mixer {
public:
    static constexpr int kVoices = 64;

    Mixer();

    void play(const SoundCue& cue);
    void setRolling(const RollingGain& gain);
    // The room is silent until its sounds are there. They can be handed over once.
    void setRoomSounds(std::unique_ptr<const RoomSounds> sounds);
    void setRoom(const RoomLevels& levels);
    void clap(Clapping c, double volume); // 0..1, on top of clapLevel()
    void setMuted(bool muted) { muted_.store(muted, std::memory_order_relaxed); }

    // Interleaved stereo at kSampleRate.
    void render(float* out, std::size_t frames);

private:
    struct Voice {
        const std::vector<float>* sound = nullptr;
        std::size_t at = 0;    // Next sample of the sound
        std::size_t wait = 0;  // Samples until it starts
        float left = 0.0f, right = 0.0f, echo = 0.0f;
    };
    struct Bank {
        std::vector<double> hardness; // Of each layer
        std::vector<std::vector<float>> sounds; // Layer by layer
        int takes = 1;
        int next = 0;
    };
    struct Clap {
        const WideSound* sound = nullptr;
        std::size_t at = 0; // Next frame of it
        float gain = 0.0f;
    };
    void renderBlock();
    void renderRoom(float* left, float* right);
    void start(const Voice& v);

    std::array<Bank, kSfxCount> bank_;
    std::array<std::vector<float>, 4> noise_; // Rolling: low left, low right, high left, high right

    static constexpr std::size_t kQueue = 256;
    std::array<Voice, kQueue> queue_{};
    std::atomic<std::size_t> written_{0}, read_{0};
    std::array<std::atomic<float>, 4> rolling_{};
    std::atomic<uint32_t> rollingBeat_{0};
    std::unique_ptr<const RoomSounds> roomSounds_;
    std::atomic<const RoomSounds*> roomReady_{nullptr};
    std::array<std::atomic<float>, 5> roomWanted_{};
    static constexpr std::size_t kClapQueue = 8;
    std::array<Clap, kClapQueue> clapQueue_{};
    std::atomic<std::size_t> clapsWritten_{0}, clapsRead_{0};
    int clapTake_ = 0;
    std::atomic<bool> muted_{false};

    // The sound card's side
    std::array<Voice, kVoices> voices_{};
    std::array<float, 4> rollingNow_{};
    std::array<float, 5> roomNow_{};
    std::array<std::size_t, 5> roomAt_{};
    std::array<Clap, 4> claps_{};
    uint32_t beatSeen_ = 0;
    std::size_t sinceBeat_ = 0, noiseAt_ = 0;
    float open_ = 1.0f; // 0 = muted
    Reverb reverb_;
    Limiter limiter_;
    std::array<float, Reverb::kBlock * 2> block_{};
    std::size_t blockLeft_ = 0; // Frames of block_ not handed out yet
};

} // namespace snooker::audio
