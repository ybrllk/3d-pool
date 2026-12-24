#pragma once

// The back of the player's card: how they play, from their last 200 shots. Raylib-free and unit-tested.

#include "core/table_geometry.hpp"

#include <array>
#include <cstdint>

namespace snooker::card {

inline constexpr int kShotsKept = 200;
inline constexpr double kFar = 1.5;     // m, white to ball and ball to pocket together
inline constexpr double kOffLine = 5.0; // Degrees off a pocket that still pass for a try at it

struct Shot {
    bool tried = false;      // A pot, or sent at a pocket; never the break
    bool made = false;       // Balls down, without a foul
    bool far = false;
    bool breakShot = false;
    bool matchPoint = false; // For either player
    int balls = 0;           // Down on the break, up to 3
    // After a pot, the player's own next shot; after a safe shot, the other player's
    enum class Next : uint8_t { None, Pending, Potted, Missed } next = Next::None;
    bool operator==(const Shot&) const = default;
};

class ShotLog { // Fixed in size: nothing is allocated while a match runs
public:
    void add(const Shot& shot);
    int size() const { return size_; }
    const Shot& at(int i) const { return shots_[slot(i)]; } // 0 is the oldest
    // Says how the last shot went on, if that is still open.
    void settle(Shot::Next next);
    bool pending() const { return size_ > 0 && at(size_ - 1).next == Shot::Next::Pending; }
    bool operator==(const ShotLog& o) const;

private:
    std::size_t slot(int i) const { return static_cast<std::size_t>((first_ + i) % kShotsKept); }
    std::array<Shot, kShotsKept> shots_{};
    int first_ = 0, size_ = 0;
};

enum class Side : uint8_t { Potting, Long, Break, Position, Safety, Nerve };
inline constexpr int kSides = 6;
struct Score {
    int value = 0; // 0 to 100
    int shots = 0; // It comes from
    bool known() const { return shots >= 10; }
};
std::array<Score, kSides> howYouPlay(const ShotLog& log);
const char* sideName(Side side);

struct Reading {
    bool tried = false, far = false;
};
// A shot that sent the first ball it hit, at `ball`, along `direction` (length 1).
Reading readShot(const TableGeometry& table, Vec2 white, Vec2 ball, Vec2 direction);

} // namespace snooker::card
