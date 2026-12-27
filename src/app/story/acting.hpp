#pragma once

// How the people of a scene move while they talk, and how fast their words come. Raylib-free and unit-tested.

#include "app/story/cast.hpp"

#include <cstdint>
#include <string_view>

namespace snooker::story {

// How a line is said, by how it ends in English: the same in every language.
enum class Manner : uint8_t { Says, Asks, Calls, Trails };
Manner mannerOf(std::string_view english);

struct Act {
    Manner manner = Manner::Says;
    bool speaks = false, told = false; // told: nobody speaks, the story does
    bool saying = false;               // Their words are still coming
    float front = 0.0f;                // 0 listening to 1 speaking, and between them on the way
    double line = 0.0;                 // s since the line began
    double clock = 0.0;                // s, for what never stops; 0: nothing moves
    int seed = 0;                      // So that two do not breathe as one
};

// Lengths are shares of the person's height, turns are in radians; + is towards the middle of the stage.
struct Pose {
    float aside = 0.0f, lift = 0.0f;
    float breath = 0.0f;           // How much taller they are
    float tilt = 0.0f, bow = 0.0f; // The head: to the side, and down
    float size = 1.0f, light = 1.0f;
};
Pose poseOf(const Act& act);

// The way in from the side: 0 outside, 1 in place, a little past it on the way.
float arrival(double since);

// The words of a line, coming as they are said.
class Words {
public:
    void begin(std::string_view text); // Nothing of them is there yet
    void update(double dt);
    void finish() { said_ = total_; }
    bool done() const { return said_ >= total_; }
    std::size_t shown(std::string_view text) const; // Bytes of the text begun with; never a part of a letter

private:
    double total_ = 0.0, said_ = 0.0; // In letters; a Chinese one counts for several, a stop for a breath
};

} // namespace snooker::story
