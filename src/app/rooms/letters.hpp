#pragma once

// Stroke letters by their distance, for what is engraved, printed or lit in the room. Raylib-free.

#include <string>

namespace snooker::letters {

// Distance (glyph units; height 1.0, y upwards) to 0-9 and the capitals the game's own name needs, and a few more.
float glyphDistance(char c, float x, float y);
// To a whole word laid out from x = 0; its width in `totalWidth`.
float textDistance(const std::string& text, float x, float y, float* totalWidth = nullptr);

} // namespace snooker::letters
