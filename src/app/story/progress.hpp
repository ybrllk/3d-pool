#pragma once

// How far the player is in each story, in a file of its own. Raylib-free and unit-tested.

#include "app/story/story.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::story {

inline constexpr int kStories = 6;
inline constexpr int kLossesForHelp = 3;
inline constexpr double kEase = 0.15; // Off a rival's skill, each time the player asks for an easier one

struct ChapterRecord {
    bool won = false, clean = false, third = false; // Its three stars; once won they stay
    bool passed = false; // Gone on without winning
    int choice = 0;      // The way last taken
    int losses = 0;      // Since it was last won
    int eased = 0;       // How often its rival was made easier
    // Of a chapter with several matches: how many are won, and what they have been like so far
    int bout = 0;
    bool fouled = false, starred = false;

    int stars() const { return won ? 1 + (clean ? 1 : 0) + (third ? 1 : 0) : 0; }
    bool done() const { return won || passed; }
    bool operator==(const ChapterRecord&) const = default;
};

// The pages of a story besides the table.
enum class Page : uint8_t { Path, Scene, Choice, Before, Card, After, EndChoice, EndScene, End };
// Where a story was left. On its path there is nothing to go back to.
struct Place {
    int chapter = 0;
    Page page = Page::Path;
    int option = 0, line = 0, ending = 0;
    bool operator==(const Place&) const = default;
};
const std::vector<Line>* linesAt(int story, const Place& place); // What is said there, if anything (telling.cpp)

struct Progress {
    std::array<std::array<ChapterRecord, kChapters>, kStories> chapters{};
    std::array<uint8_t, kStories> endings{}; // A bit for each one seen
    std::array<Place, kStories> places{};    // Where to go on

    ChapterRecord& at(int story, int chapter) { return chapters[static_cast<std::size_t>(story)][static_cast<std::size_t>(chapter)]; }
    const ChapterRecord& at(int story, int chapter) const { return chapters[static_cast<std::size_t>(story)][static_cast<std::size_t>(chapter)]; }
    bool open(int story, int chapter) const { return chapter == 0 || at(story, chapter - 1).done(); }
    int next(int story) const;       // The chapter to play; kChapters once all are done
    bool begun(int story) const;
    bool finished(int story) const { return endings[static_cast<std::size_t>(story)] != 0; }
    uint32_t finishedStories() const; // A bit for each: what items::Holdings asks for
    int stars(int story) const;
    int chaptersWon() const;         // Of all stories: each pays Chalk once
    bool operator==(const Progress&) const = default;
};

// How one match of a chapter went, or the five tries alone at the table.
struct Result {
    bool won = false;
    bool clean = false; // Without a foul by the player
    bool third = false; // What the third star asks for
};
struct News {
    enum class Next : uint8_t { Again, NextBout, Won } next = Next::Again;
    int starsBefore = 0, starsNow = 0;
    bool firstWin = false;
};
News record(Progress& progress, int story, int chapter, int option, const Result& result);

// After kLossesForHelp losses.
bool mayEase(const Progress& progress, int story, int chapter); // While there is something left to take off
bool mayGoOn(const Progress& progress, int story, int chapter); // Never past the last one
void ease(Progress& progress, int story, int chapter);
void goOn(Progress& progress, int story, int chapter);
double skillOf(const Bout& bout, const ChapterRecord& record);

// True for the first ending of the story, which gives its prize. Only once the last chapter is won.
bool end(Progress& progress, int story, int ending);

std::string serializeProgress(const Progress& progress);
// Nothing when it is not a complete file of this version, or claims a chapter without the one before it.
std::optional<Progress> parseProgress(std::string_view text);
std::filesystem::path progressFile(const std::filesystem::path& userDir); // stories.ini
bool saveProgress(const Progress& progress, const std::filesystem::path& path);
Progress loadProgress(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::story
