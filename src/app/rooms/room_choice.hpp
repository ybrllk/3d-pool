#pragma once

// Which room a match is played in: every kind of match has its own, until the player picks another one for it.
// Raylib-free and unit-tested.

#include "app/rooms/room_looks.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace snooker::rooms {

enum class Place : uint8_t { Quick, Ranked, Online, Career, Story, Practice, Training };
inline constexpr int kPlaces = 7;

std::string_view wordOf(Place place); // In the settings file
const char* nameOf(Room room);        // For the player
const char* nameOf(Place place);      // "Ranked matches"

Room suggested(Place place, int stage = 0); // `stage` of the career, from career::stageOf

using Choices = std::array<std::optional<Room>, kPlaces>; // What the player picked; empty: the suggested one
Room roomFor(const Choices& mine, Place place, int stage = 0);
void pick(Choices& mine, Place place, Room room);
void pickEverywhere(Choices& mine, Room room);
bool everywhere(const Choices& mine, Room room); // Picked for every kind of match

} // namespace snooker::rooms
