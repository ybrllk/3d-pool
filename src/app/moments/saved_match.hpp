#pragma once

// An unfinished match, kept so that it can go on after the game was closed. There is one, on this PC:
// against the computer (the career too) or between two players here. Raylib-free and unit-tested.

#include "app/card/titles.hpp"
#include "app/moments/match_stats.hpp"
#include "app/story/play.hpp"
#include "core/match_action.hpp"
#include "core/match_controller.hpp"

#include <filesystem>
#include <future>
#include <optional>
#include <string>

namespace snooker::moments {

struct SavedMatch {
    MatchConfig config{};
    int rival = -1; // Of a career match
    MatchStanding at{};
    MatchStats stats;
    std::optional<card::Watch> watch; // None in a file from before there were cards
    int chalk = 0;                    // Paid in this match so far; written after the watch, so an older file does without
    std::optional<story::Watch> story; // Of a chapter's match. Only with a watch
    std::optional<MatchAction> shot;   // The balls were running: `at` is before it, the figures are from after it was struck
};

// The shot that is running, so that closing the game takes nothing back.
struct RunningShot {
    MatchStanding from{};
    MatchAction action{};
};
std::optional<RunningShot> savedShot(const MatchController& match);

// Practice, training and online play are not kept, nor is a match that is over.
bool canKeep(const MatchController& match);

std::string packMatch(SavedMatch match);
std::string packAsBefore(SavedMatch match); // As the version before did, for the tests
// Nothing unless it is a whole file of this version, of a match the game could have played.
std::optional<SavedMatch> unpackMatch(const std::string& file);

// Follows a match and says when to write it down: with every shot, as it is struck and when it is over, every rack and decision. Until its first
// shot a new match leaves an older one alone, so a wrong press on Play loses nothing.
class MatchKeeper {
public:
    enum class Do { Nothing, Save, Forget };
    void begin(const MatchController& match, bool resumed);
    // Call every frame, after the match's update.
    Do observe(const MatchController& match);
    void touch() { touched_ = true; } // Changed by something other than play: save it with the next look
    bool started() const { return started_; }

private:
    bool started_ = false, touched_ = false;
    TurnPhase phase_ = TurnPhase::Aiming;
    int player_ = 0, frame_ = 1;
};

// The file. Written on a thread of its own, so that a slow disk never holds up a picture.
class MatchFile {
public:
    explicit MatchFile(std::filesystem::path path = {}) : path_(std::move(path)) {}
    std::optional<SavedMatch> load() const; // The file's, else its backup's: one step earlier
    void save(std::string file);
    void forget(); // And the backup: a match that is over must not come back
    // Waits for the last save, or only looks with `wait` false. False once after a failure.
    bool settled(bool wait = true);

private:
    std::filesystem::path path_; // Empty: nothing is kept
    std::future<bool> writing_;
    bool failed_ = false; // Not said yet
};

std::filesystem::path savedMatchFile(const std::filesystem::path& userDir);
std::filesystem::path savedStoryMatchFile(const std::filesystem::path& userDir); // A chapter's has a place of its own
std::filesystem::path savedRankedMatchFile(const std::filesystem::path& userDir); // And a ranked one

} // namespace snooker::moments
