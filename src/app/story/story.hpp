#pragma once

// A story of the career: seven chapters, each a scene, a match with something special and an ending. Stories are
// only data. Turning a chapter into a match and judging it is play.hpp's. Raylib-free and unit-tested.

#include "app/items/ownership.hpp"
#include "app/story/cast.hpp"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace snooker::story {

inline constexpr int kChapters = 7;

struct Line {
    Who who = Who::Nobody;
    text::Key says;
};

enum class Start : uint8_t {
    Rack,     // The break
    FourEach, // 8-ball near its end: four balls each and the 8
    FiveReds  // Snooker: five reds and the colours
};

// One match, with what is special about it.
struct Bout {
    Who rival = Who::Nobody;
    double skill = 0.0; // As in career::Rival
    GameRulesetType game = GameRulesetType::Heyball;
    int length = 1;     // Best of, or in Chinese 9-ball the points to reach
    PocketSize pockets = PocketSize::Standard;
    int clock = 0;      // Seconds a shot; 0: no clock
    std::array<int, 2> racks{}, points{}; // Won before it begins: racks, or a snooker frame's points
    double power = 1.0, breakPower = 1.0; // The most the player's cue does, as a share of the top speed
    bool rivalBreaks = false;
    Start start = Start::Rack;
    std::optional<text::Key> board = std::nullopt; // Another name than the hero's on the scoreboard
};

// What earns the third star. The first is for winning, the second for a match without a foul.
struct Star {
    enum class Kind : uint8_t {
        Run,        // `value` balls in one visit
        Break,      // A snooker break of `value`
        CleanFrame, // One frame won without a foul
    } kind = Kind::Run;
    int value = 4;
};

// A way through a chapter. Most chapters have one; with two the player chooses.
struct Option {
    std::optional<text::Key> label = std::nullopt;
    std::vector<Line> before = {};
    std::vector<Bout> bouts = {}; // One after the other: a loss starts them again
    std::vector<Line> after = {};
};

struct Chapter {
    text::Key title;
    std::vector<Line> scene;
    std::vector<Option> options;
    Star third{};
    int alone = 0; // No rival: this many points in one visit at snooker, in five tries
};

struct Ending {
    text::Key choice; // What the player picks after the last match
    text::Key title;
    std::vector<Line> scene;
};

struct Story {
    std::string_view id; // Its name in the file
    text::Key title;
    Who hero;
    text::Key games;
    text::Key pitch;
    std::vector<Chapter> chapters;
    std::array<Ending, 2> endings;
    std::string_view prize, prizeTitle; // Words of items::Thing, given with the first ending
};

const std::vector<Story>& stories();

} // namespace snooker::story
