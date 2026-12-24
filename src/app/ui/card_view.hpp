#pragma once

// Draws a player's card: the painted pictures, the writing on top, and what moves with it.

#include "app/card/card_art.hpp"
#include "app/card/card_items.hpp"
#include "app/card/entrance.hpp"
#include "app/card/how_you_play.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/rank/rank.hpp"
#include "app/story/people.hpp"
#include "app/ui/card_model.hpp"
#include "app/ui/imgui_raylib.hpp"

#include <raylib.h>

#include <array>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace snooker::ui {

struct CardFace {
    card::Look look{};
    cues::Choice cue{};
    std::string name;
    bool caret = false;                  // The name is being written
    std::optional<CardFigures> figures;  // On an opened card; without them name, title and ball are large
    std::array<card::Score, card::kSides> sides{}; // For the back
    std::optional<rank::Place> rank;     // Its emblem in the corner
    double time = 1.0;                   // s, for what moves on the card; it stands still for the same
};

struct CardMove {
    card::CardPose pose{};
    std::span<const card::Extra> extras{};
    float turned = 0.0f; // 0 the front, 1 the back, and between them on its edge
    float tilt = 0.0f;   // Degrees, how it lies in its place
    float glow = 0.0f;   // A light round it, in the colour of its frame
};

class CardView {
public:
    // The card in its place. `key` tells two cards on one screen apart: each keeps its old picture until the new one is painted.
    void draw(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& face, const UiRect& place, const CardMove& move, int key = 0);
    unsigned int small(card::Part part, int item); // A frame, a background or a ball for the strip; 0 for one still to come
    unsigned int cue(const cues::Choice& cue); // A whole one, 32 times as long as it is high; 0 while it is painted
    unsigned int emblem(rank::Tier tier, float shown); // Of a rank, without its number; 0 while it is painted
    unsigned int person(story::Who who, float shown); // Of the stories, for one shown so many pixels high; 0 while they are painted
    // Every picture draw() will need is painted, what flies about the card too. Asking starts it.
    bool ready(const CardFace& face, float width);

    float nameSize() const { return nameSize_; } // As last written, on a card 560 wide
    // Once a frame. low: smaller pictures; wait: none is left for a later frame, for pictures of the game itself.
    void next(bool low, bool wait);
    void setRank(rank::Tier tier) { tier_ = tier; } // The player's own, for the strips
    void shutdown();

private:
    enum class Kind : uint8_t { Face, Ball, Cue, Frame, Background, Person, Emblem };
    struct Slot {
        Kind kind{};
        int a = 0, b = 0, size = 0;
        rank::Tier tier{}; // For a face that shows it
        Texture2D texture{};
        std::future<card::Picture> coming; // Painted on another thread
        int idle = 0;                      // Frames since it was last wanted
    };
    Slot& slot(Kind kind, int a, int b, int size, rank::Tier tier = {});
    unsigned int now(Kind kind, int a, int b, int size, rank::Tier tier = {}); // Waits for it
    int faceSize(float width) const;
    void front(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const UiRect& r, float u);
    void back(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const UiRect& r, float u);
    void extra(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const card::Extra& x, const UiRect& r);
    void ball(ImDrawList* dl, const ImGuiRaylibBackend& gui, int item, ImVec2 middle, float across, bool large);
    void motion(ImDrawList* dl, const CardFace& f, const UiRect& r, float u, float bright);

    std::vector<std::unique_ptr<Slot>> slots_;
    rank::Tier tier_{};
    std::array<unsigned int, 2> last_{}; // The face each card showed last
    float nameSize_ = 0.0f;
    bool low_ = false, wait_ = false, smallMade_ = false;
};

// A flat sign for an entrance, for the strip.
void entranceSign(ImDrawList* dl, int entrance, const UiRect& r);
// The picture of an item for a strip, in its place: a title on a plate, a ball in the middle.
void cardItemPicture(ImDrawList* dl, const ImGuiRaylibBackend& gui, CardView& cards, card::Part part, int item, const UiRect& p);
// A soft light: full in the middle, nothing at the rim.
void softLight(ImDrawList* dl, ImVec2 middle, float rx, float ry, ImU32 col);

} // namespace snooker::ui
