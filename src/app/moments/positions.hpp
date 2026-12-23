#pragma once

// Positions the player kept to practise: from practice, or from the middle of a match. Raylib-free
// and unit-tested. Each is a file of its own on this PC.

#include "core/match_controller.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace snooker::moments {

struct Position {
    MatchConfig table{}; // The game, its table and its pockets, as practice
    MatchSnapshot at{};
};

// Not while the balls roll or a question is open, nor before the break: a rack is no position.
bool canKeepPosition(const MatchController& match);
Position positionOf(const MatchController& match);

std::string packPosition(const Position& p);
std::optional<Position> unpackPosition(const std::string& file); // Nothing unless whole, and of this version

class PositionBook {
public:
    static constexpr int kPlaces = 6;
    // An empty folder: nothing is written, but the places work.
    void open(std::filesystem::path folder);
    const std::optional<Position>& at(int place) const { return places_[static_cast<std::size_t>(place)]; }
    bool keep(int place, const Position& p); // False when it could not be written; it is there until the game closes
    void forget(int place);

private:
    std::filesystem::path file(int place) const;
    std::filesystem::path folder_;
    std::array<std::optional<Position>, kPlaces> places_{};
};

} // namespace snooker::moments
