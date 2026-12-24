#pragma once

// Raylib/ImGui-free half of the "My card" screen: what it says and where everything goes.

#include "app/card/card_items.hpp"
#include "app/moments/records.hpp"
#include "app/ui/home_model.hpp"

#include <array>
#include <string>
#include <vector>

namespace snooker::ui {

// What the card says of the player; a dash while there is nothing to say.
struct CardFigures {
    std::string won, bestRun, highBreak;     // On the front
    std::string matches, matchesWon, cleared; // On the back, with the high break
};
CardFigures cardFigures(const moments::Records& records);

// The card on a dark stage, and under it a bar with the five parts and a strip of the items for one.
struct CardLayout {
    UiRect stage, card, home, turnOver, rename, entrance, bar, note;
    UiRect store; // Instead of the note, for what is sold
    std::array<UiRect, card::kParts> parts{};
    std::vector<UiRect> strip; // Runs off both sides of the window
};
CardLayout cardLayout(float width, float height, float scale, int items, float scroll);
float cardMaxScroll(int items, float width, float scale);
float cardScrollTo(int item, int items, float scroll, float width, float scale);

// The part being changed and the item with the marker, which the card shows whether it is owned or not.
struct CardChoice {
    card::Part part = card::Part::Frame;
    int item = 0;
    bool operator==(const CardChoice&) const = default;
};
// Puts the marker there. What is owned is on the card at once; true when that changed `mine`.
bool chooseCardItem(const items::Holdings& holdings, card::Look& mine, CardChoice& c, int item);
void chooseCardPart(const items::Holdings& holdings, const card::Look& mine, CardChoice& c, card::Part part); // On the item in use
card::Look cardShown(const items::Holdings& holdings, const card::Look& mine, const CardChoice& c);

struct CardItemView {
    std::string name;
    std::string how;  // In a few words, how it is had; empty once it is
    std::string rule; // The whole of it, for a title that is won
    bool inUse = false;
    bool sold = false; // In the store, and not had yet
};
CardItemView cardItem(const items::Holdings& holdings, const card::Look& mine, card::Part part, int item);

// Before a match: the player's card and whom they meet, a name or a second card.
struct EntranceLayout {
    UiRect mine, theirs;
    UiRect vs;    // "vs", and against the computer the name and a line under it
    UiRect words; // What is played
    UiRect skip;
};
EntranceLayout entranceLayout(float width, float height, float scale, bool twoCards);
// A match won: the card, and the middle of the panel with the result beside it.
struct WinLayout {
    UiRect card;
    float panelX = 0.0f;
};
WinLayout winLayout(float width, float height, float scale, float panelWidth);

} // namespace snooker::ui
