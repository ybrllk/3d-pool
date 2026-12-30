#pragma once

// Whether a box can be in the picture at all: what cannot is not sent to the graphics card. Free of Raylib.

#include <algorithm>
#include <array>
#include <span>

namespace snooker::renderer {

struct ViewBox {
    std::array<float, 3> low{}, high{};
};

inline ViewBox boxAround(std::span<const float> positions) { // x, y, z of each point
    ViewBox b;
    for (std::size_t i = 0; i + 2 < positions.size(); i += 3)
        for (std::size_t a = 0; a < 3; ++a) {
            b.low[a] = i == 0 ? positions[a] : std::min(b.low[a], positions[i + a]);
            b.high[a] = i == 0 ? positions[a] : std::max(b.high[a], positions[i + a]);
        }
    return b;
}

// `m`: from the table to the picture (projection x view), by columns as OpenGL has it. Says no only if all eight corners lie
// beyond the same edge of the picture.
inline bool mayBeSeen(const ViewBox& box, const std::array<float, 16>& m) {
    std::array<int, 6> beyond{};
    for (int c = 0; c < 8; ++c) {
        const float x = c & 1 ? box.high[0] : box.low[0], y = c & 2 ? box.high[1] : box.low[1], z = c & 4 ? box.high[2] : box.low[2];
        std::array<float, 4> p{};
        for (std::size_t r = 0; r < 4; ++r) p[r] = m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r];
        for (std::size_t a = 0; a < 3; ++a) {
            if (p[a] < -p[3]) ++beyond[a * 2];
            if (p[a] > p[3]) ++beyond[a * 2 + 1];
        }
    }
    return std::none_of(beyond.begin(), beyond.end(), [](int n) { return n == 8; });
}

} // namespace snooker::renderer
