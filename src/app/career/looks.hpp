#pragma once

// Cloth and cue finishes. The first of each is there from the start; beating a stage's boss opens
// the next one. Looks only: they never change how anything plays. Raylib-free and unit-tested.

#include "app/career/progress.hpp"
#include "app/text/strings.hpp"

#include <array>

namespace snooker::career {

struct Rgb {
    unsigned char r = 0, g = 0, b = 0;
};

struct ClothLook {
    text::Key name;
    std::array<float, 3> linear; // What the renderer lights
    Rgb swatch;                  // How it looks on the table, for the menus
};

struct CueLook {
    text::Key name;
    Rgb shaft, forearm, rings, wrap;
    bool metalForearm = false;
};

inline constexpr int kLooks = kStages + 1;

const std::array<ClothLook, kLooks>& cloths();
const std::array<CueLook, kLooks>& cues();

bool lookUnlocked(const Progress& p, int look);
// The chosen look if it is open, else the first.
int usableLook(const Progress& p, int look);
// The boss whose defeat opens it; -1 for the first.
int lookBoss(int look);

} // namespace snooker::career
