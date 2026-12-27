#pragma once

// The sound of a room with people in it: its air, voices nobody can make out, clapping, and two
// pieces of music. All of it is made here, like the other sounds; nothing is a recording and the
// music is the game's own. Deterministic, and needs no sound card.

#include "app/audio/sfx_synth.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace snooker::audio {

// Left and right in turn, in 16 bits: minutes of it stay small.
struct WideSound {
    std::vector<int16_t> samples;
    std::size_t frames() const { return samples.size() / 2; }
    double seconds() const { return static_cast<double>(frames()) / kSampleRate; }
};

// These four go round without a seam.
WideSound roomAir();                     // Ventilation, far away
WideSound voices(int people, bool hall); // A room full of talk; a hall is larger and further off
WideSound clubMusic();                   // A slow trio: electric piano, bass and brushes
WideSound walkOnMusic();                 // For the players coming in

// Clapping that sets in, goes on for about `seconds` and thins out.
WideSound applause(int people, double seconds, bool hall, uint32_t seed);

enum class Clapping : uint8_t {
    Few,    // The people in a club
    Polite, // A hall, for a good shot
    Warm,   // A hall, for a rack
    Long,   // A hall, for the match
    Count
};
constexpr int kClappings = static_cast<int>(Clapping::Count);

struct RoomSounds {
    WideSound air, club, hall, music, walkOn;
    std::array<std::array<WideSound, 2>, kClappings> claps; // Two takes of each
};
RoomSounds makeRoomSounds(); // Takes a moment: not on the game's own thread

} // namespace snooker::audio
