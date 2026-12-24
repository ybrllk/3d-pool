#pragma once

// The one place that says how a thing is had, a cue or a part of the player's card, and whether the player has it.
// Raylib-free and unit-tested.

#include "app/career/progress.hpp"

#include <cstdint>
#include <string>

namespace snooker::items {

// The last three wait for the store and the stories.
enum class How : uint8_t { Free, Boss, Stars, Deed, Chalk, Gold, Story };

struct Need {
    How how = How::Free;
    int value = 0; // The boss (index into career::rivals()), the career stars, the deed, or the price
};

// What the titles that claim skill are given for. Saved by name (card/card_book.cpp).
enum class Deed : uint8_t { Champion, RackRunner, Century, CleanHands, BigGold, GiantKiller, Comeback, StraightShooter };
inline constexpr int kDeeds = 8;
constexpr uint32_t bit(Deed d) { return 1u << static_cast<unsigned>(d); }

struct Holdings {
    const career::Progress& career;
    uint32_t deeds = 0; // A bit for each one done
};

bool has(const Holdings& mine, const Need& need);
// "Beat The Landlord"; empty for what is had.
std::string howToGet(const Holdings& mine, const Need& need);
std::string deedRule(Deed d); // The whole of what it takes, in a sentence

} // namespace snooker::items
