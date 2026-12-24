#pragma once

// The large paintings for the card: landscapes, a pond, the sky, and the banner of a rank. White writing goes over the upper
// left and along the bottom, so those stay dark and calm (a test looks).

#include "app/card/card_page.hpp"
#include "app/rank/rank.hpp"

#include <string_view>

namespace snooker::card {

// False for one that is not painted here.
bool paintScene(paint::Page& page, std::string_view background, rank::Tier tier);
bool paintRim(paint::Page& page, std::string_view frame, rank::Tier tier); // Over the plain metal of the rim
cues::Rgb rimGround(std::string_view frame, rank::Tier tier, cues::V2 p);  // That metal

} // namespace snooker::card
