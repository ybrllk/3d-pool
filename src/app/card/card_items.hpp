#pragma once

// What the player's card is made of: five parts, and the items for each. Looks only. Raylib-free and unit-tested.

#include "app/items/ownership.hpp"
#include "app/text/strings.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace snooker::card {

enum class Part : uint8_t { Frame, Background, Title, Ball, Entrance };
inline constexpr int kParts = 5;

struct Item {
    std::string_view id; // For the settings file and a friend's game: never change one
    text::Key name;
    items::Need need;
};

std::span<const Item> itemsOf(Part part); // The first is the plain one, which everyone has
int itemIndex(Part part, std::string_view id); // The plain one for an unknown word
std::string itemName(Part part, int item);     // In the language in use
bool isSkill(int title);                       // It was won: gold on the card
int titleFor(items::Deed deed);
const char* partName(Part part);
items::Thing thing(Part part, int item);
std::optional<std::pair<Part, int>> itemNamed(std::string_view word); // "frame:walnut"
bool owned(const items::Holdings& mine, Part part, int item);

using Look = std::array<int, kParts>; // An item for each part
Look known(Look look);                                       // The plain item for a number that is none
Look usable(const items::Holdings& mine, Look chosen);       // ... and for one that is not theirs (any more)

} // namespace snooker::card
