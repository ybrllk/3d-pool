#pragma once

// The cabinets of the tables with round corners: the full-size snooker table (dark rails over a gold frame, eight fluted
// legs, leather pockets with nets), the Chinese one (red rails, a silver band, six gold legs, white leather) and the
// American one (metal round a black body on four leaning legs).
// Types of table, not a maker's: no names, and proportions, patterns and profiles of our own.

#include "app/renderer/cabinet_parts.hpp"
#include "core/table_geometry.hpp"

#include <vector>

namespace snooker::renderer {

struct CabinetSize {
    float halfX = 0.0f, halfZ = 0.0f; // To the outside of the rail
    float top = 0.0f, floor = 0.0f;   // Heights over the slate
    CabinetShape shape;
    int quality = 2;
    int segs() const { return quality >= 2 ? 16 : 8; } // Pieces in each round corner
};

inline constexpr float kTourFoot = -0.222f, kSnookerFoot = -0.141f, kAmericanFoot = -0.270f; // Where the cabinet ends
inline const Surface kTanLeather{{255, 214, 178, 255}, 0.46f, 0.0f};
inline const Surface kWhiteLeather{{250, 246, 238, 255}, 0.66f, 0.0f};
inline const Surface kBlackSatin{{22, 23, 26, 255}, 0.42f, 0.0f};
inline const Surface kPocketRubber{{20, 20, 22, 255}, 0.62f, 0.0f};

void snookerRailEdge(MeshBuilder& mb, const CabinetSize& c); // For the rail shader, like the frame
void snookerBand(MeshBuilder& mb, const CabinetSize& c);
void snookerFrame(MeshBuilder& mb, const CabinetSize& c);
void snookerLegs(MeshBuilder& mb, const CabinetSize& c);
void snookerFittings(MeshBuilder& mb, const CabinetSize& c, const TableGeometry& geom); // Ball rails and rests
// Padded leather round a pocket, from the lip to the outside, with a stitched skirt: scalloped, or (white) one
// long curve, deepest in the middle. `cut`: the pocket's cut in the rail,
// from one cushion to the other; the cushions' cloth ends at clothX and clothZ.
void pocketLeather(MeshBuilder& mb, const CabinetSize& c, float clothX, float clothZ, const std::vector<Vector2>& cut, bool corner, bool white = false);

void tourRailEdge(MeshBuilder& mb, const CabinetSize& c); // For the rail shader
void tourBody(MeshBuilder& mb, const CabinetSize& c);
void tourPanel(MeshBuilder& mb, const CabinetSize& c);
void tourLegs(MeshBuilder& mb, const CabinetSize& c);

float americanRailFoot(const CabinetSize& c);
void americanRailEdge(MeshBuilder& mb, const CabinetSize& c); // For the rail shader
void americanBody(MeshBuilder& mb, const CabinetSize& c);
void americanLegs(MeshBuilder& mb, const CabinetSize& c);

} // namespace snooker::renderer
