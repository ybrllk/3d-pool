#pragma once

// Raylib/ImGui-free half of the Store screen: what it says and where everything goes.

#include "app/card/card_items.hpp"
#include "app/career/looks.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/settings_io.hpp"
#include "app/store/goods.hpp"
#include "app/ui/home_model.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker::ui {

enum class StoreTab : uint8_t { Cues, Card, Tables, Sets };
inline constexpr int kStoreTabs = 4;
const char* storeTabName(StoreTab tab);
int storeParts(StoreTab tab); // The four types of cue, the five parts of the card; else 0

// Where the marker stands: the part is a cues::Type or a card::Part, the item a place in the strip.
struct StoreChoice {
    StoreTab tab = StoreTab::Cues;
    int part = 0;
    int item = 0;
    bool operator==(const StoreChoice&) const = default;
};
// The styles, items, cloths or sets of a strip by their number: for Chalk, for Golden Eights, then what is
// won. What everyone has is not in it.
std::vector<int> storeStrip(StoreTab tab, int part);
std::optional<StoreChoice> storeAt(StoreTab tab, int part, int number);
int storeNumber(const StoreChoice& c);
items::Thing storeThing(const StoreChoice& c); // Not for a set
void stepStoreItem(StoreChoice& c, int by);
void stepStorePart(StoreChoice& c, int by); // Another type of cue keeps the style
void stepStoreTab(StoreChoice& c, int by);  // Round and round

struct StoreView {
    std::string name, line;
    std::string family;     // A cue's
    std::string note;       // A set: what its parts cost alone
    std::string how;        // How it is won, for what is not sold
    std::string use;        // The button of an owned one
    bool premium = false, owned = false, inUse = false;
    items::How coin = items::How::Chalk;
    int price = 0;          // For what is still missing of it; 0 when it is not sold, or owned
    std::string money;      // "$0.99"
    store::Offer all;       // A cue: the rest of its style, `price` for this player. No parts: not to be had, or no more than the cue itself
    bool canAll = false;    // Using all four would change something
};
StoreView storeView(const items::Holdings& mine, const app::AppSettings& used, const StoreChoice& c);
// What is owned of it is used from now on.
void useGood(const items::Holdings& mine, app::AppSettings& used, const StoreChoice& c);

// The small window before Chalk is spent.
struct StoreAsk {
    StoreChoice item{};
    bool all = false; // All four of the style
};
StoreAsk storeAsk(const StoreChoice& c, bool all);
store::Offer offerOf(const StoreAsk& ask);
struct AskView {
    std::string title, what, advice;
    int price = 0, have = 0;
    bool enough = false;
    int rest = 0; // Left afterwards, or missing
};
AskView askView(const items::Holdings& mine, int chalk, const StoreAsk& ask);

std::string thousands(int n);     // "2,450"
std::string dollars(int golden); // What that many Golden Eights cost: "$0.99"

// The item on a dark stage, and under it a bar with its parts and a strip.
struct StoreLayout {
    UiRect stage, bar;
    UiRect title, chalk, home;
    std::array<UiRect, kStoreTabs> tabs{};
    UiRect name, prev, next;
    UiRect look, buy, under; // Try it, buy or use it, and the line below that
    UiRect card;                 // The player's card
    std::array<UiRect, cues::kTypes> cues{}; // A set's: each lies slanting in its place
    std::vector<UiRect> parts;
    UiRect all;                  // On the right above the strip
    std::vector<UiRect> strip;   // Runs off both sides of the window
};
StoreLayout storeLayout(float width, float height, float scale, StoreTab tab, int cards, float scroll);
float storeMaxScroll(int cards, float width, float scale);
float storeScrollTo(int card, int cards, float scroll, float width, float scale);

} // namespace snooker::ui
