#pragma once

#include "core/types.hpp"

#include <array>
#include <vector>

namespace snooker {

struct RailSegment {
    Vec2 a;
    Vec2 b;
    Vec2 normal; // Inward unit normal pointing into the playing surface
};

struct CushionKnuckle {
    Vec2 center;
    double radius = 0.05;
    int pocketIndex = 0;
};

struct PocketZone {
    int index = 0;
    Vec2 mouthCenter; // Midpoint of the pocket throat
    Vec2 dropCenter;  // Center of slate drop hole
    double dropRadius = 0.045;
    bool isCorner = true;
};

enum class PracticeDrill : uint8_t {
    Standard15Red = 0,
    LineUpDrill = 1,
    ColorsClearance = 2
};

// Analytical WPBSA Snooker table geometry shared by Physics, Rules, and 3D Mesh Generator
class TableGeometry {
public:
    explicit TableGeometry(const TableSpec& spec = TableSpec{});

    const TableSpec& spec() const { return spec_; }
    const std::array<RailSegment, 6>& rails() const { return rails_; }
    const std::array<CushionKnuckle, 12>& knuckles() const { return knuckles_; }
    const std::array<PocketZone, 6>& pockets() const { return pockets_; }

    // Official spots on the slate
    Vec2 spotForColor(BallColor color) const;

    // Checks whether a cue ball position is legally inside or on the line of the "D"
    bool isInsideD(const Vec2& pos) const;

    // Clamps an arbitrary XZ cursor position to the nearest valid point inside the "D"
    Vec2 clampToD(const Vec2& pos) const;

    // Checks whether pos is within the playing cushion bounds (not overlapping rails/pockets)
    bool isValidTablePosition(const Vec2& pos) const;

    // Checks if pos overlaps any active ball in state (optionally ignoring one ball id)
    bool isPositionFree(const TableState& state, const Vec2& pos, int ignoreBallId = -1,
                        double margin = 0.0005) const;

    // Computes minimum legal cue elevation (degrees) so the cue shaft clears cushions & blocking balls
    double computeMinCueElevationDeg(const TableState& state, double aimYaw) const;

    // WPBSA official color respotting algorithm:
    // 1. Own spot if free
    // 2. Highest-value free color spot (Black -> Pink -> Blue -> Brown -> Green -> Yellow)
    // 3. Nearest valid position to own spot on the straight line toward the top cushion (-Z)
    Vec2 findRespotPosition(const TableState& state, BallColor color, int ignoreBallId = -1) const;

    // Rack / drill builders
    TableState createStandardRack() const;
    TableState createPracticeDrill(PracticeDrill drill) const;

    // Corner & middle pocket geometry constants (useful for procedural mesh building)
    double cornerCutOffset() const { return cornerCut_; }
    double middleCutOffset() const { return middleCut_; }

private:
    TableSpec spec_;
    double cornerCut_ = 0.0;
    double middleCut_ = 0.0;
    std::array<RailSegment, 6> rails_{};
    std::array<CushionKnuckle, 12> knuckles_{};
    std::array<PocketZone, 6> pockets_{};

    void buildGeometry();
};

} // namespace snooker
