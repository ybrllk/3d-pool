#pragma once

// The styles a cue comes in and the four types every style has. Looks only. Raylib-free and unit-tested.

#include "app/items/ownership.hpp"
#include "app/text/strings.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace snooker::cues {

enum class Type : uint8_t { Play, Break, Jump, Snooker };
inline constexpr int kTypes = 4;

enum class Family : uint8_t { None, Club, Classic, Modern, Eastern, Neon, Royal };

struct Style {
    std::string_view id; // For the settings file: never change one
    text::Key name;
    Family family;
    items::Need need; // Chalk: 200 a cue; Golden Eights: 20
};

inline constexpr int kStyles = 24;
const std::array<Style, kStyles>& styles(); // The first is the house cue, which everyone has
int styleIndex(std::string_view id);        // The house cue for an unknown one

const char* familyName(Family f); // In the language in use; "" for None
const char* typeName(Type t);

using CueSet = std::array<int, kTypes>; // A style for each type

} // namespace snooker::cues
