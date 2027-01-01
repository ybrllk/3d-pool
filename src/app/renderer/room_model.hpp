#pragma once

// A room modelled in Blender (tools/room-model), with its light saved in its points. Free of Raylib.

#include "core/types.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace snooker::renderer {

// The numbers stand in the file
enum class RoomPiece : uint8_t {
    Still,  // Shown as it was lit
    Floor,  // The same, polished: lights show in it
    Glow,   // Lines and faces of lamps
    CarpetChinese, CarpetSnooker, CarpetAmerican, // The stage, with the shadow of each table
    Count
};

struct RoomModelPart {
    RoomPiece piece = RoomPiece::Still;
    float bright = 1.0f;          // What a full colour stands for, in light
    std::vector<float> positions; // x, y, z: metres, y = 0 where the table stands
    std::vector<uint8_t> light;   // Colour of each point, as on a screen; the last is 255
    std::vector<uint16_t> indices;
};
using RoomModel = std::vector<RoomModelPart>;

RoomPiece carpetUnder(TableKind table);

// Reads a file written by tools/room-model/export.py. Nothing if it is broken.
std::optional<RoomModel> readRoomModel(std::span<const uint8_t> file);
const std::optional<RoomModel>& arenaModel(); // Unpacked once

namespace room_files { // assets/room, put into the program while it is built (cmake/embed.cmake)
std::span<const uint8_t> arena();
}

} // namespace snooker::renderer
