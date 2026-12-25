#pragma once

// What moves over a card's painting: petals, sparks, falling stars, a gleam round the frame. Worked out from the time alone,
// in the card's own units; the same for the same time.

#include "app/card/card_art.hpp"
#include "app/card/card_items.hpp"
#include "app/cues/cue_canvas.hpp"

#include <array>
#include <span>

namespace snooker::card {

struct Glint {
    enum class Kind : uint8_t { Dust, Spark, Star, Petal, Streak, Ring, Light } kind = Kind::Dust;
    float x = 0.0f, y = 0.0f, size = 0.0f; // Across; a streak's length
    float alpha = 1.0f, turn = 0.0f;       // Degrees; a streak flies this way
    Rgb colour{}, core{};
};
struct Motion {
    std::array<Glint, 56> all{};
    int count = 0;
    float flash = 0.0f; // Lightning over the whole card, 0 to 1
    float gleam = -1.0f; // Where the light on the rim is, 0 to 1 clockwise from the top left; below 0 none
    Rgb gleamColour{};
    std::span<const Glint> list() const& { return {all.data(), static_cast<std::size_t>(count)}; }
    std::span<const Glint> list() const&& = delete; // It would point into something already gone
};
Motion motionOf(const Look& look, rank::Tier tier, double t);
float overWriting(cues::V2 at); // 1 behind the title or the name, where a bright star would spoil a letter; 0 away from them
cues::V2 onRim(float share, float across = 0.0f); // Once round for 0 to 1; across: -1 its outer edge, 0 its middle, 1 its inner one

} // namespace snooker::card
