#pragma once

// The rooms the table can stand in, and how each is lit. Raylib-free and unit-tested. What is painted on their walls is
// in room_art.hpp, what they are built of in renderer/club_scene.cpp.

#include "app/input/camera_rig.hpp"

#include <array>
#include <optional>
#include <string_view>

namespace snooker::rooms {

enum class Room { Plain, Club, Arena, Loft, Studio };
inline constexpr int kRooms = 5;

std::string_view wordOf(Room room);                   // For the command line
std::optional<Room> roomNamed(std::string_view word); // Empty for none

struct Xyz {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// Over the table: how the lamp looks when a ball mirrors it. All give the cloth the same shape of light.
enum class Lamp { Panel, Shades, Ring, Tubes };

// A light on the walls or in the hall; the floor and the balls mirror it.
struct Glow {
    Xyz at;              // Height above the floor
    float size = 0.2f;   // Metres; the light spreads from a ball of it
    Xyz colour;          // Linear
};
inline constexpr int kGlows = 8;

struct Light {
    Lamp lamp = Lamp::Panel;
    Xyz radiance{4.6f, 4.4f, 4.1f};
    Xyz above{0.060f, 0.057f, 0.055f}, below{0.020f, 0.017f, 0.015f}; // The hall itself, from its ceiling and its floor
    Xyz fill{0.55f, 0.52f, 0.48f};
    float exposure = 1.0f;
    float around = 1.0f; // How much of its light the hall keeps, away from the table
    bool mirrors = false; // Balls and lacquer show the lamp, the cloth and each other
    std::array<Glow, kGlows> glows{};
    int count = 0;
};

const Light& lightOf(Room room);
input::RoomBounds cameraRoom(Room room); // Where the camera can go: in the arena not among the people

} // namespace snooker::rooms
