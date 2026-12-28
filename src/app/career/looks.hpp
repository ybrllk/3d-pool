#pragma once

// The cloths. The first is there from the start, beating a stage's boss opens one of the next four, and the store sells the rest. Looks only: they never change how anything plays. Raylib-free and unit-tested.

#include "app/items/ownership.hpp"
#include "app/text/strings.hpp"
#include "core/types.hpp"

#include <array>
#include <string_view>

namespace snooker::career {

struct Rgb {
    unsigned char r = 0, g = 0, b = 0;
};

struct ClothLook {
    std::string_view id; // For the settings file: never change one
    text::Key name;
    std::array<float, 3> linear; // What the renderer lights
    Rgb swatch;                  // How it looks on the table, for the menus
    items::Need need;
    bool eight = false;          // A faint 8 in the middle
};

inline constexpr int kLooks = 9;

const std::array<ClothLook, kLooks>& cloths(); // 1 to 4: what the bosses open, in their order
// As it lies on that kind of table: the tournament cloth is green, yellower for Chinese pool, and blue on an American one.
const ClothLook& clothFor(int look, TableKind table);
int lookIndex(std::string_view id);            // The first for an unknown word
items::Thing clothThing(int look);

bool lookUnlocked(const items::Holdings& mine, int look);
// The chosen look if it is theirs, else the first.
int usableLook(const items::Holdings& mine, int look);
// "Beat The Landlord", "300 Chalk"; empty for one that is owned.
std::string howToGetLook(const items::Holdings& mine, int look);

} // namespace snooker::career
