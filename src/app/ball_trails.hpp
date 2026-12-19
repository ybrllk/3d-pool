#pragma once
// Fading trails on the cloth that show where each ball went during a shot (Raylib-free,
// unit-tested). Fixed-size storage: recording never allocates.

#include "core/types.hpp"

#include <array>

namespace snooker::app {

class BallTrails {
public:
    static constexpr int kMaxPoints = 192;       // Per ball
    static constexpr double kSpacing = 0.012;    // m between recorded points
    static constexpr double kHold = 2.5;         // s the full trail stays after the balls stop
    static constexpr double kFade = 1.0;         // s to fade out after that

    struct Trail {
        std::array<Vec2, kMaxPoints> pts{};
        int count = 0;
        int first = 0; // Ring start once the trail is full (oldest point)
        const Vec2& at(int i) const { return pts[static_cast<std::size_t>((first + i) % kMaxPoints)]; }
    };

    void clear();
    // Call every frame. `shotRunning` starts a fresh set of trails on its rising edge.
    void update(const TableState& table, bool shotRunning, double dt);
    // 0..1: whole-trail opacity (1 while the shot runs, fading after rest).
    double opacity() const;
    const Trail& trail(int ballId) const { return trails_[static_cast<std::size_t>(ballId)]; }
    bool visible() const { return opacity() > 0.0; }

private:
    std::array<Trail, kMaxBalls> trails_{};
    bool running_ = false;
    double sinceRest_ = 1e9;
};

} // namespace snooker::app
