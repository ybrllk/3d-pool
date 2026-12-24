#pragma once

// Paints the cues: one picture per style that goes round the handle. No picture files, and no GPU here.

#include "app/cues/cue_styles.hpp"

#include <cstdint>
#include <vector>

namespace snooker::cues {

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

struct Picture {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};

// What a handle picture's fourth channel says of the surface.
inline constexpr uint8_t kLacquer = 0, kWrap = 128, kGilt = 190, kMetal = 255; // Gilt: gold leaf, still gold in the shade

// The handle unrolled: across the picture from the joint to the rubber, down it once round. Height: width / 8.
// The playing and the break cue have the same one.
Picture paintHandle(int style, Type type, int width);
// Two styles are painted right up to the tip: this one is the ferrule and the shaft, from the tip's end to the joint.
bool ownFront(int style);
Picture paintFront(int style, Type type, int width); // Only for those
// The ash shaft of a snooker cue, with its arrows of grain. One for all the others. Height: width / 8.
Picture paintAsh(int width);
// A shortened handle seen from the side, lit, on a clear ground, for the menus. Height: width / 8.
Picture sideView(int style, Type type, int width);
// The whole cue seen from the side, the tip on the left, a little thicker than it is. Height: width / 32.
Picture wholeCue(int style, Type type, int width);
// The colour it is remembered by.
Rgb mainColour(int style);
Rgb glowColour(int style); // The first of its colours that is one, not black, white or grey

} // namespace snooker::cues
