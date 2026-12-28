#pragma once

// The outline of a table whose corners are round, seen from above.

#include "app/renderer/cut_sheet.hpp"
#include "core/types.hpp"

#include <array>
#include <vector>

namespace snooker::renderer {

struct OutlinePoint {
    SheetPoint at, out; // `out`: the way out of the table, length 1
};

// Four quarter circles of `segs` pieces each, from the corner at -x -z on through +x -z. The number of points does not
// depend on the size, so a strip can join one outline to another.
std::vector<OutlinePoint> roundedOutline(float halfX, float halfZ, float round, int segs);

// How far a point lies inside such an outline; below 0 outside it. The rail-top shader works it out the same way.
float insideEdge(SheetPoint p, float halfX, float halfZ, float round);

// The sheet of cloth without its four corners, so that it stays inside such an outline.
std::vector<std::array<SheetPoint, 3>> roundSheet(const std::vector<std::array<SheetPoint, 3>>& sheet, float halfX, float halfZ, float round);

// How each kind of table is rounded, in metres.
struct CabinetShape {
    float round = 0.0f;   // Radius of the corners; 0 = square
    float roll = 0.0f;    // The rail's edge rolls over from here
    float clothIn = 0.0f; // The sheet of cloth over the slate ends this far inside the outside of the rail, round corners too
    float skin = 0.0f;    // The side of the table at the height of the slate, as far inside the outline
};
CabinetShape cabinetShape(TableKind kind);

} // namespace snooker::renderer
