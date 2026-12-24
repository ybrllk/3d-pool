#pragma once

// Draws the rank emblems with their light, the home screen's card about the player's rank, and what a ranked match changed.

#include "app/ui/card_view.hpp"
#include "app/ui/rank_model.hpp"

namespace snooker::ui {

// The emblem with its middle at `c`, `across` wide. `t`: s, for what moves round it; it stands still for the same t.
struct EmblemLook {
    bool aura = true;
    bool pips = true;  // One to three under it for the division
    float alpha = 1.0f;
};
void rankEmblem(ImDrawList* dl, const ImGuiRaylibBackend& gui, CardView& cards, const rank::Place& place, ImVec2 c, float across, double t, const EmblemLook& look = {});
void rankBar(ImDrawList* dl, const rank::Place& place, float fill, const UiRect& r);
// Four points of light, or any other thing that moves with an aura.
void drawMote(ImDrawList* dl, const Mote& m, ImVec2 at, float across, ImU32 colour, ImU32 light);
void rankCardPicture(ImDrawList* dl, const ImGuiRaylibBackend& gui, CardView& cards, const RankCard& card, const UiRect& r, double t);
// Over the whole window, after a ranked match. True when it is over.
bool drawRankChange(const rank::Change& change, double t, double aura, CardView& cards, const ImGuiRaylibBackend& gui);

void drawAllRanks(CardView& cards, const ImGuiRaylibBackend& gui); // Side by side, for a picture

} // namespace snooker::ui
