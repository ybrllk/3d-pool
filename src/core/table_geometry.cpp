#include "core/table_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrt2 = 1.41421356237309504880;
constexpr double kSqrt3 = 1.73205080756887729352;
} // namespace

TableGeometry::TableGeometry(const TableSpec& spec) : spec_(spec) {
    buildGeometry();
}

void TableGeometry::buildGeometry() {
    const double hw = spec_.halfWidth();
    const double hl = spec_.halfLength();
    const double rc = spec_.cornerKnuckleRadius;
    const double rm = spec_.middleKnuckleRadius;

    // Solve cornerCut so the surface-to-surface gap between the two C1-tangent corner knuckles
    // equals spec_.cornerMouthWidth:
    //   sqrt(2) * (cornerCut + rc) - 2 * rc = cornerMouthWidth
    cornerCut_ = (spec_.cornerMouthWidth + (2.0 - kSqrt2) * rc) / kSqrt2;

    // Solve middleCut so the gap between the two C1-tangent middle knuckles equals middleMouthWidth:
    //   2 * middleCut - 2 * rm = middleMouthWidth
    middleCut_ = 0.5 * spec_.middleMouthWidth + rm;

    // 6 straight rail segments with inward unit normals:
    // 0: Top cushion (z = -hl, normal = +Z)
    rails_[0] = {{-hw + cornerCut_, -hl}, {+hw - cornerCut_, -hl}, {0.0, +1.0}};
    // 1: Baulk cushion (z = +hl, normal = -Z)
    rails_[1] = {{+hw - cornerCut_, +hl}, {-hw + cornerCut_, +hl}, {0.0, -1.0}};
    // 2: Left-Upper cushion (x = -hw, z in [-hl+cornerCut, -middleCut], normal = +X)
    rails_[2] = {{-hw, -hl + cornerCut_}, {-hw, -middleCut_}, {+1.0, 0.0}};
    // 3: Left-Lower cushion (x = -hw, z in [+middleCut, +hl-cornerCut], normal = +X)
    rails_[3] = {{-hw, +middleCut_}, {-hw, +hl - cornerCut_}, {+1.0, 0.0}};
    // 4: Right-Upper cushion (x = +hw, z in [-hl+cornerCut, -middleCut], normal = -X)
    rails_[4] = {{+hw, -middleCut_}, {+hw, -hl + cornerCut_}, {-1.0, 0.0}};
    // 5: Right-Lower cushion (x = +hw, z in [+middleCut, +hl-cornerCut], normal = -X)
    rails_[5] = {{+hw, +hl - cornerCut_}, {+hw, +middleCut_}, {-1.0, 0.0}};

    // Pockets indexed 0..5:
    // 0: Top-Left (-hw, -hl)
    // 1: Top-Right (+hw, -hl)
    // 2: Middle-Left (-hw, 0)
    // 3: Middle-Right (+hw, 0)
    // 4: Baulk-Left (-hw, +hl)
    // 5: Baulk-Right (+hw, +hl)
    const double cornerMouthShift = 0.5 * (cornerCut_ - rc);
    const double cornerDropOut = 0.018;
    const double cornerDropRad = 0.047;

    // Corner 0: Top-Left
    knuckles_[0] = {{-hw - rc, -hl + cornerCut_}, rc, 0};
    knuckles_[1] = {{-hw + cornerCut_, -hl - rc}, rc, 0};
    pockets_[0]  = {0, {-hw + cornerMouthShift, -hl + cornerMouthShift},
                    {-hw - cornerDropOut, -hl - cornerDropOut}, cornerDropRad, true};

    // Corner 1: Top-Right
    knuckles_[2] = {{+hw + rc, -hl + cornerCut_}, rc, 1};
    knuckles_[3] = {{+hw - cornerCut_, -hl - rc}, rc, 1};
    pockets_[1]  = {1, {+hw - cornerMouthShift, -hl + cornerMouthShift},
                    {+hw + cornerDropOut, -hl - cornerDropOut}, cornerDropRad, true};

    // Middle 2: Left
    knuckles_[4] = {{-hw - rm, -middleCut_}, rm, 2};
    knuckles_[5] = {{-hw - rm, +middleCut_}, rm, 2};
    pockets_[2]  = {2, {-hw - 0.020, 0.0}, {-hw - 0.072, 0.0}, 0.044, false};

    // Middle 3: Right
    knuckles_[6] = {{+hw + rm, -middleCut_}, rm, 3};
    knuckles_[7] = {{+hw + rm, +middleCut_}, rm, 3};
    pockets_[3]  = {3, {+hw + 0.020, 0.0}, {+hw + 0.072, 0.0}, 0.044, false};

    // Corner 4: Baulk-Left
    knuckles_[8] = {{-hw - rc, +hl - cornerCut_}, rc, 4};
    knuckles_[9] = {{-hw + cornerCut_, +hl + rc}, rc, 4};
    pockets_[4]  = {4, {-hw + cornerMouthShift, +hl - cornerMouthShift},
                    {-hw - cornerDropOut, +hl + cornerDropOut}, cornerDropRad, true};

    // Corner 5: Baulk-Right
    knuckles_[10] = {{+hw + rc, +hl - cornerCut_}, rc, 5};
    knuckles_[11] = {{+hw - cornerCut_, +hl + rc}, rc, 5};
    pockets_[5]   = {5, {+hw - cornerMouthShift, +hl - cornerMouthShift},
                     {+hw + cornerDropOut, +hl + cornerDropOut}, cornerDropRad, true};
}

Vec2 TableGeometry::spotForColor(BallColor color) const {
    const double bz = spec_.baulkLineZ();
    switch (color) {
        case BallColor::Yellow: return {+spec_.dRadius, bz};
        case BallColor::Green:  return {-spec_.dRadius, bz};
        case BallColor::Brown:  return {0.0, bz};
        case BallColor::Blue:   return {0.0, 0.0};
        case BallColor::Pink:   return {0.0, spec_.pinkSpotZ()};
        case BallColor::Black:  return {0.0, spec_.blackSpotZ()};
        case BallColor::Cue:    return {+0.12, bz + 0.14}; // Default break-off spot inside D
        case BallColor::Red:    return {0.0, spec_.pinkSpotZ() - 2.0 * spec_.ballRadius - 0.002};
    }
    return {0.0, 0.0};
}

bool TableGeometry::isInsideD(const Vec2& pos) const {
    const double bz = spec_.baulkLineZ();
    // D extends toward baulk cushion (+Z) from the baulk line (z >= bz)
    if (pos.z < bz - 1e-6) return false;
    const double dx = pos.x;
    const double dz = pos.z - bz;
    return (dx * dx + dz * dz) <= (spec_.dRadius + 1e-6) * (spec_.dRadius + 1e-6);
}

Vec2 TableGeometry::clampToD(const Vec2& pos) const {
    const double bz = spec_.baulkLineZ();
    double dx = pos.x;
    double dz = std::max(0.0, pos.z - bz);
    double r = std::sqrt(dx * dx + dz * dz);
    if (r > spec_.dRadius && r > 1e-9) {
        double scale = spec_.dRadius / r;
        dx *= scale;
        dz *= scale;
    }
    return {dx, bz + dz};
}

bool TableGeometry::isValidTablePosition(const Vec2& pos) const {
    const double r = spec_.ballRadius;
    const double hw = spec_.halfWidth() - r - 0.001;
    const double hl = spec_.halfLength() - r - 0.001;
    if (pos.x < -hw || pos.x > hw || pos.z < -hl || pos.z > hl) return false;
    for (const auto& k : knuckles_) {
        Vec2 d = pos - k.center;
        double minDist = k.radius + r + 0.001;
        if (d.lengthSq() < minDist * minDist) return false;
    }
    return true;
}

bool TableGeometry::isPositionFree(const TableState& state, const Vec2& pos,
                                   int ignoreBallId, double margin) const {
    const double minDist = 2.0 * spec_.ballRadius + margin;
    const double minDistSq = minDist * minDist;
    for (const auto& b : state.balls) {
        if (!b.inTable || b.pocketed || b.id == ignoreBallId) continue;
        double dx = pos.x - b.pos.x;
        double dz = pos.z - b.pos.z;
        if (dx * dx + dz * dz < minDistSq) return false;
    }
    return true;
}

double TableGeometry::computeMinCueElevationDeg(const TableState& state, double aimYaw) const {
    const auto& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return 0.0;

    // Cue extends BACKWARD from cue ball along -aimDir
    const Vec2 aimDir{std::sin(aimYaw), -std::cos(aimYaw)};
    const Vec2 backDir{-aimDir.x, -aimDir.z};

    const double R = spec_.ballRadius;
    const double hw = spec_.halfWidth();
    const double hl = spec_.halfLength();
    // Cushion top sits slightly above ball center (~0.015m above equator)
    const double cushionTopHeight = spec_.cushionHeight + 0.006;
    const double cueTipHeight = R;
    const double shaftHalfRadius = 0.0055; // ~11mm ferrule/shaft tapering

    double minElevRad = 0.0;

    // 1. Check distance backward along shaft to table cushion rail surround
    // Cushions rise above the playing surface outside |x| > hw or |z| > hl
    auto checkRail = [&](double coord, double dirComp, double bound) {
        if (std::abs(dirComp) < 1e-6) return;
        double t = (bound - coord) / dirComp;
        if (t > 0.005 && t < 0.85) {
            double clearanceY = (cushionTopHeight + shaftHalfRadius) - cueTipHeight;
            if (clearanceY > 0.0) {
                double reqAngle = std::atan2(clearanceY, t);
                minElevRad = std::max(minElevRad, reqAngle);
            }
        }
    };
    checkRail(cue.pos.x, backDir.x, +hw);
    checkRail(cue.pos.x, backDir.x, -hw);
    checkRail(cue.pos.z, backDir.z, +hl);
    checkRail(cue.pos.z, backDir.z, -hl);

    // 2. Check blocking balls located behind the cue ball along backDir
    for (const auto& b : state.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        Vec2 rel{b.pos.x - cue.pos.x, b.pos.z - cue.pos.z};
        double along = rel.dot(backDir);
        if (along <= 0.01 || along > 0.90) continue; // Only check balls directly behind cue ball
        Vec2 perp = rel - backDir * along;
        double lateralDist = perp.length();
        double lateralClearance = R + shaftHalfRadius + 0.004;
        if (lateralDist < lateralClearance) {
            // Vertical profile of spherical blocking ball at lateral offset
            double ballTopAtLateral = R + std::sqrt(std::max(0.0, R * R - lateralDist * lateralDist));
            double neededY = (ballTopAtLateral + shaftHalfRadius + 0.003) - cueTipHeight;
            if (neededY > 0.0) {
                double reqAngle = std::atan2(neededY, std::max(0.02, along - R * 0.5));
                minElevRad = std::max(minElevRad, reqAngle);
            }
        }
    }

    double deg = minElevRad * (180.0 / kPi);
    // Clamp to a practical snooker elevation ceiling (max 60 deg)
    return std::clamp(deg, 0.0, 60.0);
}

Vec2 TableGeometry::findRespotPosition(const TableState& state, BallColor color,
                                       int ignoreBallId) const {
    const Vec2 ownSpot = spotForColor(color);

    // 1. Own spot available?
    if (isValidTablePosition(ownSpot) && isPositionFree(state, ownSpot, ignoreBallId)) {
        return ownSpot;
    }

    // 2. Highest-value unoccupied color spot (WPBSA Rule 3.7(a))
    constexpr std::array<BallColor, 6> kPriority = {
        BallColor::Black, BallColor::Pink, BallColor::Blue,
        BallColor::Brown, BallColor::Green, BallColor::Yellow
    };
    for (BallColor candidateColor : kPriority) {
        Vec2 spot = spotForColor(candidateColor);
        if (isValidTablePosition(spot) && isPositionFree(state, spot, ignoreBallId)) {
            return spot;
        }
    }

    // 3. Nearest available point to own spot on the straight line toward the top cushion (-Z)
    //    without touching another ball (WPBSA Rule 3.7(b)).
    const double step = 0.001; // 1 mm search step
    const double minZ = -spec_.halfLength() + spec_.ballRadius + 0.002;
    for (double z = ownSpot.z - step; z >= minZ; z -= step) {
        Vec2 p{ownSpot.x, z};
        if (isValidTablePosition(p) && isPositionFree(state, p, ignoreBallId)) {
            return p;
        }
    }

    // 4. Fallback if top-cushion side is completely packed: search toward baulk cushion (+Z)
    const double maxZ = spec_.halfLength() - spec_.ballRadius - 0.002;
    for (double z = ownSpot.z + step; z <= maxZ; z += step) {
        Vec2 p{ownSpot.x, z};
        if (isValidTablePosition(p) && isPositionFree(state, p, ignoreBallId)) {
            return p;
        }
    }

    return ownSpot;
}

TableState TableGeometry::createStandardRack() const {
    TableState state{};
    const double R = spec_.ballRadius;

    auto initBall = [&](int id, BallColor color, const Vec2& xz, bool inTable = true) {
        BallState& b = state.balls[id];
        b.id = id;
        b.color = color;
        b.pos = {xz.x, R, xz.z};
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.orientation = {1.0, 0.0, 0.0, 0.0};
        b.pocketed = !inTable;
        b.inTable = inTable;
        b.pocketIndex = -1;
        b.dropAnim = 0.0;
    };

    // Cue ball starts on default break-off spot inside D
    initBall(kCueBallId, BallColor::Cue, spotForColor(BallColor::Cue));

    // 15 Reds in equilateral triangle behind Pink spot
    const double spacing = 2.0 * R + 0.0002; // 0.2 mm numerical rack clearance
    const double rowDz = 0.5 * kSqrt3 * spacing;
    const double apexZ = spec_.pinkSpotZ() - 2.0 * R - 0.002; // 2 mm gap behind Pink

    int redId = kFirstRedId;
    for (int row = 0; row < 5; ++row) {
        double z = apexZ - row * rowDz;
        double startX = -0.5 * row * spacing;
        for (int col = 0; col <= row; ++col) {
            double x = startX + col * spacing;
            initBall(redId++, BallColor::Red, {x, z});
        }
    }

    // 6 Color balls on official spots
    initBall(kYellowId, BallColor::Yellow, spotForColor(BallColor::Yellow));
    initBall(kGreenId,  BallColor::Green,  spotForColor(BallColor::Green));
    initBall(kBrownId,  BallColor::Brown,  spotForColor(BallColor::Brown));
    initBall(kBlueId,   BallColor::Blue,   spotForColor(BallColor::Blue));
    initBall(kPinkId,   BallColor::Pink,   spotForColor(BallColor::Pink));
    initBall(kBlackId,  BallColor::Black,  spotForColor(BallColor::Black));

    return state;
}

TableState TableGeometry::createPracticeDrill(PracticeDrill drill) const {
    if (drill == PracticeDrill::Standard15Red) {
        return createStandardRack();
    }

    TableState state = createStandardRack();
    const double R = spec_.ballRadius;

    if (drill == PracticeDrill::ColorsClearance) {
        // Remove all 15 reds; leave the 6 colors on their spots and cue ball in the D
        for (int id = kFirstRedId; id <= kLastRedId; ++id) {
            state.balls[id].inTable = false;
            state.balls[id].pocketed = true;
        }
        Vec2 cueStart{-0.14, spec_.baulkLineZ() + 0.16};
        state.balls[kCueBallId].pos = {cueStart.x, R, cueStart.z};
        return state;
    }

    if (drill == PracticeDrill::LineUpDrill) {
        // Classic Century Break Line-Up Drill:
        // All 6 colors on spots; 15 reds spaced cleanly along the center line between Brown & Black
        // skipping the Blue and Pink spots.
        const double zBrown = spec_.baulkLineZ();
        const double zBlue = 0.0;
        const double zPink = spec_.pinkSpotZ();
        const double zBlack = spec_.blackSpotZ();

        auto placeSegment = [&](int& id, double zStart, double zEnd, int count) {
            for (int i = 1; i <= count && id <= kLastRedId; ++i) {
                double t = static_cast<double>(i) / static_cast<double>(count + 1);
                double z = zStart + t * (zEnd - zStart);
                state.balls[id].pos = {0.0, R, z};
                state.balls[id].inTable = true;
                state.balls[id].pocketed = false;
                ++id;
            }
        };

        int id = kFirstRedId;
        // 6 reds between Brown and Blue, 6 reds between Blue and Pink, 3 reds between Pink and Black
        placeSegment(id, zBrown, zBlue, 6);
        placeSegment(id, zBlue, zPink, 6);
        placeSegment(id, zPink, zBlack, 3);

        // Place cue ball nicely angled for a middle-pocket or corner-pocket starter red
        state.balls[kCueBallId].pos = {0.26, R, -0.45};
        return state;
    }

    return state;
}

} // namespace snooker
