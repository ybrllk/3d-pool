#pragma once

// Everything there is to have, with its price, and what an offer costs this player. Raylib-free and unit-tested.

#include "app/items/ownership.hpp"
#include "app/text/strings.hpp"

#include <string_view>
#include <vector>

namespace snooker::store {

struct Good {
    items::Thing thing;
    items::Need need;
};
// Every cue in each of its types, every part of the card, every cloth: free, won or sold.
const std::vector<Good>& goods();
const Good* find(std::string_view word); // Null for an unknown one

// Items sold together, or one alone. `price` is for all of it.
struct Offer {
    std::vector<items::Thing> parts;
    items::How coin = items::How::Chalk;
    int price = 0;
};
Offer one(const items::Thing& thing); // No parts when it is not for sale
Offer allFour(int style);             // The same

struct Set {
    std::string_view id;
    text::Key name;
    int style; // Of its cues
    Offer offer;
};
const std::vector<Set>& sets();

std::vector<items::Thing> missing(const items::Holdings& mine, const Offer& offer);
// What is still missing costs its share of the whole price, to the nearest step, and the last item its own price.
int priceOf(const items::Holdings& mine, const Offer& offer);
// What is missing bought without the set, its cues as all four.
int oneByOne(const items::Holdings& mine, const Offer& offer);

inline constexpr int kGoldStep = 20;                              // Golden Eights are sold in this many...
constexpr int cents(int golden) { return golden / kGoldStep * 99; } // ... for 99 US cents

} // namespace snooker::store
