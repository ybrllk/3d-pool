#pragma once

#include "core/types.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace snooker {

struct RailSegment {
    Vec2 a;
    Vec2 b;
    Vec2 normal; // Inward unit normal pointing into the playing surface
};

struct CushionKnuckle {
    Vec2 center;
    double radius = 0.04;
    int pocketIndex = 0;
};

struct ThroatWall {
    Vec2 a;             // C1-tangent start point on circular knuckle
    Vec2 b;             // C1-tangent end point on curved pocket back-liner arc
    Vec2 normal;        // Inward unit normal pointing toward pocket centerline
    int pocketIndex = 0;
};

struct PocketBackArc {
    Vec2 center;        // Concave arc center (coincides with dropCenter)
    Vec2 outwardDir;    // Unit vector pointing straight into back of pocket
    double radius = 0.048;
    double halfAngle = 1.6755;
    double cosHalfAngle = -0.1045;
    int pocketIndex = 0;
};

struct PocketZone {
    int index = 0;
    Vec2 mouthCenter; // Midpoint of the pocket throat between knuckles
    Vec2 dropCenter;  // Center of slate drop hole (strictly behind knuckle exclusion circles)
    double dropRadius = 0.0345;
    bool isCorner = true;
    Vec2 outwardDir{};
};

enum class PracticeDrill : uint8_t {
    Standard15Red = 0,
    LineUpDrill = 1,
    ColorsClearance = 2
};

// Analytical parametric table geometry shared by Physics, Rules, and 3D Mesh Generator
class TableGeometry {
public:
    explicit TableGeometry(const TableSpec& spec = TableSpec::joyQ8Heyball());

    const TableSpec& spec() const { return spec_; }
    const std::array<RailSegment, 6>& rails() const { return rails_; }
    const std::array<CushionKnuckle, 12>& knuckles() const { return knuckles_; }
    const std::array<ThroatWall, 12>& throatWalls() const { return throatWalls_; }
    const std::array<PocketBackArc, 6>& pocketBackArcs() const { return pocketBackArcs_; }
    const std::array<PocketZone, 6>& pockets() const { return pockets_; }
    // Player-facing name of a pocket ("Top-left corner", "Right side"); top is the rack end.
    static const char* pocketName(int index);

    // Official spots on the slate
    Vec2 spotForColor(BallColor color) const;

    // Checks whether a cue ball position is legally inside or on the line of the "D"
    bool isInsideD(const Vec2& pos) const;

    // Clamps an arbitrary XZ cursor position to the nearest valid point inside the "D"
    Vec2 clampToD(const Vec2& pos) const;

    // Checks whether a cue ball position is legally behind (or on) the head string (+Z kitchen)
    bool isBehindHeadString(const Vec2& pos) const;

    // Clamps an arbitrary XZ cursor position to a valid spot behind the head string
    Vec2 clampBehindHeadString(const Vec2& pos) const;

    // Checks whether pos is within the playing cushion bounds (not overlapping rails/knuckles/pockets)
    bool isValidTablePosition(const Vec2& pos) const;

    // Checks if pos overlaps any active ball in state (optionally ignoring one ball id)
    bool isPositionFree(const TableState& state, const Vec2& pos, int ignoreBallId = -1,
                        double margin = 0.0005) const;

    // Balls saved on a table whose holes were smaller may lie over one of these: they go to its edge
    void clearHoles(TableState& state) const;

    // Finds a valid, unoccupied cue-ball spot honoring kitchen / D constraints
    Vec2 findValidCueBallSpot(bool behindHeadString, bool inD, const TableState& state) const;

    // How far the cue rises by itself for a centre hit, over the cushion and the balls behind the cue
    // ball (degrees). Other hits: CueRoom.
    double computeMinCueElevationDeg(const TableState& state, double aimYaw) const;

    // WPBSA official color respotting algorithm:
    // 1. Own spot if free
    // 2. Highest-value free color spot (Black -> Pink -> Blue -> Brown -> Green -> Yellow)
    // 3. Nearest valid position to own spot on the straight line toward the top cushion (-Z)
    Vec2 findRespotPosition(const TableState& state, BallColor color, int ignoreBallId = -1) const;

    // Rack / drill builders
    TableState createHeyballRack(uint64_t seed = 1) const;
    // 1 at the front, 9 in the middle, the rest shuffled. nineOnSpot is the Chinese tournament rack:
    // the 9 (not the 1) on the foot spot and the 2 at the back.
    TableState createNineBallRack(uint64_t seed = 1, bool nineOnSpot = false) const;
    TableState createSnookerRack() const;
    TableState createStandardRack() const;
    TableState createPracticeDrill(PracticeDrill drill) const;
    TableState createPracticeDrill(int drillIndex) const;

    // Corner & middle pocket geometry constants (useful for procedural mesh building)
    double cornerCutOffset() const { return cornerCut_; }
    double middleCutOffset() const { return middleCut_; }

private:
    TableSpec spec_;
    double cornerCut_ = 0.0;
    double middleCut_ = 0.0;
    std::array<RailSegment, 6> rails_{};
    std::array<CushionKnuckle, 12> knuckles_{};
    std::array<ThroatWall, 12> throatWalls_{};
    std::array<PocketBackArc, 6> pocketBackArcs_{};
    std::array<PocketZone, 6> pockets_{};

    void buildGeometry();
};

} // namespace snooker
