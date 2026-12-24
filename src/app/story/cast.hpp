#pragma once

// Everybody who speaks or plays in a story. All of them are made up. Raylib-free.

#include "app/text/strings.hpp"
#include "core/ruleset_types.hpp"

#include <cstdint>

namespace snooker::story {

enum class Who : uint8_t {
    Nobody, // The storyteller
    Wen, Odile, Dell, Tomas, Kofi, Juno, // The heroes, in the order of their stories
    Benny, Marlow, Fen, Dominic, Landlord, Ruby, Carlo, Mei, Ostrow, Sable, Quill, Jet, Lin, Ines, Brandt, Okoro, Locksmith, // From the ladder
    Hal, Dora, Bram, Rosa, // Who only play in stories
    Reporter, Coach, Sponsor, Parent, // Who only speak
    Count
};
inline constexpr int kCast = static_cast<int>(Who::Count);

struct Someone {
    text::Key name;
    AIStyle style = AIStyle::Balanced;
    int ladder = -1;    // Index into career::rivals(), or -1
    bool plays = false; // Can be met at the table
};
const Someone& someone(Who who);

} // namespace snooker::story
