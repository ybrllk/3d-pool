#pragma once

// What is painted on the walls and floors of the rooms, and the signs. Drawn at start-up, so the game ships no image
// files. Raylib-free and unit-tested.

#include "app/cues/cue_art.hpp"
#include "app/rooms/room_looks.hpp"

#include <span>

namespace snooker::rooms {

using cues::Picture;

enum class Art {
    Herringbone, Panelling, Rug, Leather, Bar, Fire,        // Club
    Screen, Crowd, Ribbon, Beam,                            // Arena
    Brick, Concrete, Skyline, NeonEight, NeonShot, NeonName, // Loft
    Columns,                                                // Studio
    CanvasInk, CanvasKoi, CanvasRack, CanvasBlossom, CanvasSky, CanvasThunder // The pictures on the Club's walls
};
inline constexpr int kArts = 23;

struct Size {
    float wide, high; // In centimetres on the wall
};
Size sizeOf(Art art);
bool repeats(Art art);             // It goes on without a seam, side to side (floors: both ways)
bool clear(Art art);               // Light with nothing round it: the signs and the beam
int widthOf(Art art);              // In dots, as painted for a room (Low quality shows it at half the size)
std::span<const Art> artOf(Room room); // Everything painted for it
Picture paint(Art art, int width); // Row 0 is the top. Clear where nothing is, for the signs and the beam

} // namespace snooker::rooms
