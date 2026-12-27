#pragma once

// The soft shadows under the furniture of a room, and the soft light of a lamp on a wall: painted once, when the room is
// built, so that they cost nothing to draw. Raylib-free and unit-tested.

#include "app/cues/cue_art.hpp"

#include <span>

namespace snooker::rooms {

// What a thing covers of the floor, seen from above. Metres from the middle of the room.
struct Footprint {
    float x = 0.0f, z = 0.0f, halfX = 0.3f, halfZ = 0.3f;
    float soft = 0.25f;  // How far its shadow runs out
    float depth = 0.6f;  // 1 is black
    bool round = false;
};

// Black, as clear as the floor is lit: the whole floor of 2 * halfW by 2 * halfL. Row 0 is at -z.
cues::Picture shadeOf(std::span<const Footprint> things, float halfW, float halfL, int width);

// White light that fades out in a circle, with nothing at the edge.
cues::Picture softSpot(int width);

} // namespace snooker::rooms
