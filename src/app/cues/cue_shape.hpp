#pragma once

// The shape of each type of cue, from the tip to the rubber end. Raylib-free and unit-tested.

#include "app/cues/cue_styles.hpp"

#include <span>

namespace snooker::cues {

struct Part {
    enum class What : uint8_t { Tip, Ferrule, Shaft, Handle, Rubber };
    What what;
    double from, to;   // Metres from the tip
    double r0, r1;     // Radius at each end
};

// Without a gap. The painted picture (cue_art.hpp) goes round all the Handle parts together.
std::span<const Part> parts(Type t);
double length(Type t);
double radius(Type t, double fromTip); // 0 past the end
double handleStart(Type t);
double handleEnd(Type t);
// Which row of the painted picture (0 to 1 down it, and on) lies at `turn` round the cue: 0 to the right of the player who
// aims with it, 0.75 on top. The patterns' own row is on top, and they are upright for whoever sees the tip on the left.
double pictureRow(double turn);

} // namespace snooker::cues
