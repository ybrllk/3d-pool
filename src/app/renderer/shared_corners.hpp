#pragma once

// Triangles that touch have corners in common. Told so, the graphics card works out each of those once.

#include <cstdint>
#include <span>
#include <vector>

namespace snooker::renderer {

struct SharedCorners {
    std::vector<std::uint32_t> first;  // For each different corner, where it stands first in the list
    std::vector<std::uint16_t> places; // For each corner of the list, which of the different ones it is
};

// `corners` holds `width` numbers for each corner; only those exactly alike are shared. Empty where there are more
// different ones than 16 bits can count: draw the list as it is then.
SharedCorners shareCorners(std::span<const float> corners, std::size_t width);

} // namespace snooker::renderer
