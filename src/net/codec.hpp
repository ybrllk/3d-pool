#pragma once

#include "core/match_action.hpp"
#include "net/bytes.hpp"

#include <array>
#include <optional>
#include <string>

namespace snooker::net {

using CueStyles = std::array<int, 4>; // The style of each type of cue a player has
using CardWords = std::array<std::string, 6>; // The parts of a player's card by their names, empty for the plain one, and their rank, empty for none

// What the player at the table is doing right now, for the friend to watch. Only for show.
struct AimView {
    ShotInput shot{};
    double gap = 0.0;   // Tip to ball (m)
    double power = 0.0; // 0..1
    bool placing = false;
    Vec2 cueBall{};     // While placing
    int pocket = -1;    // Called so far
    int cue = 0;        // The type in hand, 0..3
    bool operator==(const AimView& o) const {
        return shot.aimYaw == o.shot.aimYaw && shot.elevationDeg == o.shot.elevationDeg && shot.tipOffsetX == o.shot.tipOffsetX &&
               shot.tipOffsetY == o.shot.tipOffsetY && gap == o.gap && power == o.power && placing == o.placing &&
               cueBall.x == o.cueBall.x && cueBall.z == o.cueBall.z && pocket == o.pocket && cue == o.cue;
    }
};

// Each has its bytes and back. Nothing comes back from bytes that are too few, too many, or hold a
// number the game could not have made.
Bytes pack(const MatchConfig& settings); // Of a match between two people
Bytes pack(const MatchAction& action);
Bytes pack(const MatchSnapshot& snapshot);
Bytes pack(const AimView& aim);
std::optional<MatchConfig> unpackSettings(std::span<const uint8_t> in);
std::optional<MatchAction> unpackAction(std::span<const uint8_t> in);
std::optional<MatchSnapshot> unpackSnapshot(std::span<const uint8_t> in, const MatchController& match);
std::optional<AimView> unpackAim(std::span<const uint8_t> in);

// A name to show: whole UTF-8 characters without control or invisible ones, at most kNameLength of them.
inline constexpr std::size_t kNameLength = 12;
inline constexpr std::size_t kNameBytes = 4 * kNameLength;
std::string cleanName(const std::string& name);
inline constexpr std::size_t kCardWordBytes = 24;
CardWords cleanCard(const CardWords& card); // Small letters and digits; anything else is the plain part

} // namespace snooker::net
