#pragma once

// The golden dragon that winds along the hardest cue to get, from the sleeve over the joint to the shaft.

#include "app/cues/cue_canvas.hpp"

namespace snooker::cues {

struct DragonCue { // Millimetres from the end of the tip
    float joint;   // Where the shaft meets the handle; 0 without a shaft
    float end;     // The rubber
    float nose;    // Of the dragon. It looks towards the tip.
    float pitch;   // Along the cue for each time round
};

// Red lacquer with the dragon on it, on whatever part of the cue the canvas shows.
void paintDragon(Canvas& c, const DragonCue& cue);

} // namespace snooker::cues
