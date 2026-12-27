#pragma once

// A flat sheet with round holes in it, as triangles: the cloth over the slate. The holes are in the shape itself, so the
// graphics card may skip what the balls and the table hide.

#include <array>
#include <vector>

namespace snooker::renderer {

struct SheetPoint {
    float x = 0.0f, z = 0.0f;
};
struct SheetHole {
    SheetPoint at;
    float radius = 0.0f;
};

// The sheet spans -halfX..halfX and -halfZ..halfZ. Each hole lies well inside it, clear of the others, and gets
// `corners` corners. No edge meets another one part of the way along it, so no speck shows between two triangles.
std::vector<std::array<SheetPoint, 3>> cutSheet(float halfX, float halfZ, const std::vector<SheetHole>& holes, int corners);

} // namespace snooker::renderer
