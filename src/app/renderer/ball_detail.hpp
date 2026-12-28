#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace snooker::renderer {

// How finely a ball is built: rings from pole to pole, with twice as many slices round it.
inline constexpr std::array<int, 3> kBallRings{14, 22, 36};

// How far its outline is inside a true circle at worst, in pixels.
inline double ballOutlineError(int rings, double radiusPx) { return radiusPx * (1.0 - std::cos(std::numbers::pi / (2.0 * rings))); }

// The coarsest of them that still looks round at this size on the screen, and at most `finest`. With edge smoothing every
// triangle costs, so a ball at the far end of the table does without those that nobody can see.
inline int ballDetail(double radiusPx, int finest) {
    int i = 0;
    while (i < finest && ballOutlineError(kBallRings[static_cast<std::size_t>(i)], radiusPx) > 0.125) ++i;
    return i;
}

} // namespace snooker::renderer
