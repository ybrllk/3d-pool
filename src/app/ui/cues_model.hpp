#pragma once

// Raylib/ImGui-free half of the Cues screen: what it says and where everything goes.

#include "app/cues/cue_rack.hpp"
#include "app/ui/home_model.hpp"

#include <array>
#include <string>
#include <vector>

namespace snooker::ui {

// A row of cards of one width along the bottom of a screen: how far it can be pushed to the left, and the
// nearest place at which one of them is wholly in view.
float stripMax(int cards, float cardWidth, float width, float scale);
float stripTo(int card, int cards, float cardWidth, float scroll, float width, float scale);
UiRect stripCard(int card, float cardWidth, float scale, float scroll, float y, float height);

// The cue on a dark stage, and under it a bar with the four types and a strip of all styles.
struct CuesLayout {
    UiRect stage, name, tryIt, use, useAll, home, prev, next, bar;
    std::array<UiRect, cues::kTypes> types{};
    std::vector<UiRect> strip; // Runs off both sides of the window
};
// `scroll`: how far the strip has been pushed to the left.
CuesLayout cuesLayout(float width, float height, float scale, float scroll);
float maxScroll(float width, float scale);
// The nearest scroll at which this style is wholly in view.
float scrollTo(int style, float scroll, float width, float scale);

struct CuesView {
    std::string name, family, type;
    std::string how; // How it is had; empty once it is
    bool owned = false, inUse = false, allInUse = false;
    bool sold = false;   // In the store, and not had yet
    bool canAll = false; // Using all four would change something
};
CuesView cuesView(const items::Holdings& mine, const cues::CueSet& used, const cues::Choice& shown);
// The four once this style is put to all of them; what is not owned stays as it is.
cues::CueSet useAllFour(const items::Holdings& mine, cues::CueSet used, int style);

} // namespace snooker::ui
