#pragma once

// The painted cues: each covered from the joint to the cap by one picture, without a wrap. Drawn after crafts and materials
// (cast resin, folded steel, mended lacquer, leaded glass), never after anyone's product.

#include "app/cues/cue_canvas.hpp"

#include <string_view>

namespace snooker::cues {

struct Stretch {      // Millimetres; the canvas may show any part of it
    float joint;      // Where the shaft meets the handle; 0 without a shaft
    float end;        // The rubber
    float trim;       // Size of the rings and the cap: 1 on a whole cue, less in the menus
};

bool inGallery(std::string_view style);
bool galleryFront(std::string_view style); // Those that go on over the shaft
void paintGallery(Canvas& c, std::string_view style, const Stretch& cue);
Rgb galleryColour(std::string_view style); // To remember it by

} // namespace snooker::cues
