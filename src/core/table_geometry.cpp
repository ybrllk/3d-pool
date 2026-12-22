#include "core/table_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace snooker {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrt2 = 1.41421356237309504880;
constexpr double kInvSqrt2 = 0.70710678118654752440;
constexpr double kSqrt3 = 1.73205080756887729352;

uint64_t splitmix64(uint64_t& state) {
    uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

template <std::size_t N>
void deterministicShuffle(std::array<int, N>& arr, uint64_t& rng) {
    for (std::size_t i = N - 1; i > 0; --i) {
        std::size_t j = static_cast<std::size_t>(splitmix64(rng) % (i + 1));
        std::swap(arr[i], arr[j]);
    }
}

BallColor poolBallFallbackColor(int number) {
    switch (number) {
        case 1:  case 9:  return BallColor::Yellow;
        case 2:  case 10: return BallColor::Blue;
        case 3:  case 11: return BallColor::Red;
        case 4:  case 12: return BallColor::Pink;
        case 5:  case 13: return BallColor::Red;
        case 6:  case 14: return BallColor::Green;
        case 7:  case 15: return BallColor::Brown;
        case 8:           return BallColor::Black;
        default:          return BallColor::Cue;
    }
}
} // namespace

TableGeometry::TableGeometry(const TableSpec& spec) : spec_(spec) {
    buildGeometry();
}

void TableGeometry::buildGeometry() {
    const double hw = spec_.halfWidth();
    const double hl = spec_.halfLength();
    const double R = spec_.ballRadius;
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

    // Local pocket frames (origin V, outward axis u, transverse axis v):
    // 0: Top-Left (-hw, -hl)
    // 1: Top-Right (+hw, -hl)
    // 2: Middle-Left (-hw, 0)
    // 3: Middle-Right (+hw, 0)
    // 4: Baulk-Left (-hw, +hl)
    // 5: Baulk-Right (+hw, +hl)
    struct PocketFrame {
        Vec2 origin;
        Vec2 u;
        Vec2 v;
        bool isCorner;
    };

    const std::array<PocketFrame, 6> frames = {{
        {{-hw, -hl}, {-kInvSqrt2, -kInvSqrt2}, {+kInvSqrt2, -kInvSqrt2}, true},
        {{+hw, -hl}, {+kInvSqrt2, -kInvSqrt2}, {-kInvSqrt2, -kInvSqrt2}, true},
        {{-hw, 0.0}, {-1.0, 0.0},              {0.0, +1.0},               false},
        {{+hw, 0.0}, {+1.0, 0.0},              {0.0, +1.0},               false},
        {{-hw, +hl}, {-kInvSqrt2, +kInvSqrt2}, {+kInvSqrt2, +kInvSqrt2}, true},
        {{+hw, +hl}, {+kInvSqrt2, +kInvSqrt2}, {-kInvSqrt2, +kInvSqrt2}, true},
    }};

    const double kCornerFlareRad = spec_.cornerJawFlareDeg * (kPi / 180.0);
    const double kMiddleFlareRad = spec_.middleJawFlareDeg * (kPi / 180.0);
    constexpr double kJawDropClearance = 0.004; // Corners: +4.0 mm non-overlap clearance
    const double kMiddleShelf = spec_.middleShelf; // Side pockets: 6 mm shelf (WPA 0-9.5 mm)
    constexpr double kMinThroatWall = 0.003;    // Shortest straight jaw facing behind a knuckle

    for (int p = 0; p < 6; ++p) {
        const auto& f = frames[p];
        const double W = f.isCorner ? spec_.cornerMouthWidth : spec_.middleMouthWidth;
        const double rk = f.isCorner ? rc : rm;
        const double phi = f.isCorner ? kCornerFlareRad : kMiddleFlareRad;

        auto toWorld = [&](double s, double vCoord) -> Vec2 {
            return f.origin + f.u * s + f.v * vCoord;
        };

        const double wK = 0.5 * W + rk;
        const double sK = f.isCorner ? ((kSqrt2 - 1.0) * rk - 0.5 * W) : rk;

        // C1-tangent circular knuckles matching straight rail endpoints
        const Vec2 kMinus = toWorld(sK, -wK);
        const Vec2 kPlus  = toWorld(sK, +wK);
        knuckles_[2 * p + 0] = {kMinus, rk, p};
        knuckles_[2 * p + 1] = {kPlus,  rk, p};

        // Mouth center (midpoint between knuckles)
        const Vec2 mouthCenter = toWorld(sK, 0.0);

        // Drop hole. Corners: strictly behind the knuckle exclusion circles,
        //   dist(K_+/-, D) == (rk + R) + rDrop + kJawDropClearance,
        // which leaves the WPA corner shelf (25-57 mm from the mouth line to the hole edge).
        // Middle pockets: the WPA side-pocket shelf is only 0-9.5 mm, so the hole sits right
        // behind the nose line (s = 0); a ball that reaches the throat drops instead of resting
        // on a long ledge between the jaws.
        const double rDrop = std::max(0.5 * W - 0.008, R + 0.004);
        double sD = 0.0;
        if (f.isCorner && spec_.cornerShelf >= 0.0) {
            // WPA cut: the hole starts a fixed shelf behind the mouth line
            sD = sK + spec_.cornerShelf + rDrop;
        } else if (f.isCorner) {
            const double dReq = (rk + R) + rDrop + kJawDropClearance;
            const double axialOffset = std::sqrt(std::max(1e-6, dReq * dReq - wK * wK));
            sD = sK + axialOffset;
        } else {
            // ...but never so far forward that the angled throat walls (knuckle tangent at s0,
            // flared by phi) would run backwards: they need sD - s0 > v0 * tan(phi).
            const double s0Wall = sK + rk * std::sin(phi);
            const double v0Wall = wK - rk * std::cos(phi);
            sD = std::max(kMiddleShelf + rDrop, s0Wall + v0Wall * std::tan(phi) + kMinThroatWall);
        }
        const Vec2 dropCenter = toWorld(sD, 0.0);

        pockets_[p] = {p, mouthCenter, dropCenter, rDrop, f.isCorner, f.u};

        // C1-tangent angled jaw throat walls connecting knuckles to concave back-liner arc
        const double sinPhi = std::sin(phi);
        const double cosPhi = std::cos(phi);

        const double s0 = sK + rk * sinPhi;
        const double v0 = wK - rk * cosPhi;

        const double rArc = v0 * cosPhi + (sD - s0) * sinPhi;
        const double s1 = sD - rArc * sinPhi;
        const double v1 = rArc * cosPhi;

        const Vec2 p0Minus = toWorld(s0, -v0);
        const Vec2 p1Minus = toWorld(s1, -v1);
        const Vec2 nMinus  = (f.u * sinPhi + f.v * cosPhi).normalized();

        const Vec2 p0Plus = toWorld(s0, +v0);
        const Vec2 p1Plus = toWorld(s1, +v1);
        const Vec2 nPlus  = (f.u * sinPhi - f.v * cosPhi).normalized();

        throatWalls_[2 * p + 0] = {p0Minus, p1Minus, nMinus, p};
        throatWalls_[2 * p + 1] = {p0Plus,  p1Plus,  nPlus,  p};

        // Concave curved pocket back-liner arc C1-tangent to both throat walls
        const double halfAngle = 0.5 * kPi + phi;
        pocketBackArcs_[p] = {dropCenter, f.u, rArc, halfAngle, std::cos(halfAngle), p};
    }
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
        // Proportional break-off spot inside D (works cleanly on both JOY Q8 9-ft & WPBSA 12-ft)
        case BallColor::Cue:    return {+0.41 * spec_.dRadius, bz + 0.48 * spec_.dRadius};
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

bool TableGeometry::isBehindHeadString(const Vec2& pos) const {
    return pos.z >= spec_.headStringZ - 1e-6 && std::abs(pos.x) <= spec_.halfWidth() - spec_.breakBoxSideGap + 1e-6 &&
           isValidTablePosition(pos);
}

Vec2 TableGeometry::clampBehindHeadString(const Vec2& pos) const {
    const double R = spec_.ballRadius;
    const double maxX = std::max(0.0, std::min(spec_.halfWidth() - R - 0.002, spec_.halfWidth() - spec_.breakBoxSideGap));
    const double minZ = spec_.headStringZ;
    const double maxZ = std::max(minZ, spec_.halfLength() - R - 0.002);

    Vec2 p{
        std::clamp(pos.x, -maxX, +maxX),
        std::clamp(pos.z, minZ, maxZ)
    };

    for (int iter = 0; iter < 3; ++iter) {
        for (const auto& k : knuckles_) {
            Vec2 d = p - k.center;
            const double minDist = k.radius + R + 0.002;
            const double d2 = d.lengthSq();
            if (d2 < minDist * minDist) {
                Vec2 dir = (d2 > 1e-12) ? (d / std::sqrt(d2)) : Vec2{0.0, -1.0};
                p = k.center + dir * minDist;
            }
        }
        for (const auto& pk : pockets_) {
            Vec2 d = p - pk.dropCenter;
            const double minDist = pk.dropRadius + spec_.pocketEdgeRadius + 0.002;
            const double d2 = d.lengthSq();
            if (d2 < minDist * minDist) {
                Vec2 dir = (d2 > 1e-12) ? (d / std::sqrt(d2)) : Vec2{0.0, -1.0};
                p = pk.dropCenter + dir * minDist;
            }
        }
        p.x = std::clamp(p.x, -maxX, +maxX);
        p.z = std::clamp(p.z, minZ, maxZ);
    }

    return p;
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
    for (const auto& pk : pockets_) {
        Vec2 d = pos - pk.dropCenter;
        double minDist = pk.dropRadius + spec_.pocketEdgeRadius + 0.001;
        if (d.lengthSq() <= minDist * minDist) return false;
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

Vec2 TableGeometry::findValidCueBallSpot(bool behindHeadString, bool inD,
                                         const TableState& state) const {
    const double R = spec_.ballRadius;
    const double bz = spec_.baulkLineZ();
    const double dR = spec_.dRadius;
    const double hsZ = spec_.headStringZ;
    const double defaultBreakZ = std::min(hsZ + 0.12, spec_.halfLength() - 3.0 * R);

    if (inD) {
        const std::array<Vec2, 4> preferred = {{
            spotForColor(BallColor::Cue),
            {0.0, bz + 0.48 * dR},
            {-0.41 * dR, bz + 0.48 * dR},
            {0.0, bz + 0.05}
        }};
        for (const auto& c : preferred) {
            if (isInsideD(c) && isValidTablePosition(c) && isPositionFree(state, c, kCueBallId)) {
                return c;
            }
        }
        for (double rad = 0.0; rad <= dR + 1e-6; rad += 0.015) {
            for (int k = 0; k <= 16; ++k) {
                double ang = (kPi * static_cast<double>(k)) / 16.0;
                Vec2 p{rad * std::cos(ang), bz + rad * std::sin(ang)};
                if (isInsideD(p) && isValidTablePosition(p) && isPositionFree(state, p, kCueBallId)) {
                    return p;
                }
            }
        }
        return clampToD({0.0, bz + 0.48 * dR});
    }

    if (behindHeadString) {
        const std::array<Vec2, 4> preferred = {{
            {0.0, defaultBreakZ},
            {+0.15, defaultBreakZ},
            {-0.15, defaultBreakZ},
            {0.0, hsZ + 0.02}
        }};
        for (const auto& c : preferred) {
            if (isBehindHeadString(c) && isPositionFree(state, c, kCueBallId)) {
                return c;
            }
        }
        const double maxX = spec_.halfWidth() - R - 0.01;
        const double maxZ = spec_.halfLength() - R - 0.01;
        for (double z = hsZ + 0.01; z <= maxZ; z += 0.02) {
            for (double ax = 0.0; ax <= maxX; ax += 0.02) {
                Vec2 p1{+ax, z};
                if (isBehindHeadString(p1) && isPositionFree(state, p1, kCueBallId)) return p1;
                if (ax > 1e-6) {
                    Vec2 p2{-ax, z};
                    if (isBehindHeadString(p2) && isPositionFree(state, p2, kCueBallId)) return p2;
                }
            }
        }
        return clampBehindHeadString({0.0, defaultBreakZ});
    }

    const std::array<Vec2, 4> preferred = {{
        {0.0, defaultBreakZ},
        {0.0, 0.0},
        {0.0, hsZ},
        {0.0, spec_.footSpotZ + 0.25}
    }};
    for (const auto& c : preferred) {
        if (isValidTablePosition(c) && isPositionFree(state, c, kCueBallId)) {
            return c;
        }
    }

    const double maxX = spec_.halfWidth() - R - 0.01;
    const double maxZ = spec_.halfLength() - R - 0.01;
    for (double az = 0.0; az <= maxZ; az += 0.03) {
        for (double ax = 0.0; ax <= maxX; ax += 0.03) {
            const std::array<Vec2, 4> pts = {{{+ax, +az}, {-ax, +az}, {+ax, -az}, {-ax, -az}}};
            for (const auto& p : pts) {
                if (isValidTablePosition(p) && isPositionFree(state, p, kCueBallId)) {
                    return p;
                }
            }
        }
    }
    return {0.0, 0.0};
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
    // Cushion nose sits above ball equator; player bridges over rail only when within ~0.38 m
    const double cushionTopHeight = spec_.cushionHeight + 0.004;
    const double cueTipHeight = R;
    const double shaftHalfRadius = 0.0050;

    double minElevRad = 0.0;

    // 1. Check distance backward along shaft to table cushion rail surround
    auto checkRail = [&](double coord, double dirComp, double bound) {
        if (std::abs(dirComp) < 1e-6) return;
        double t = (bound - coord) / dirComp;
        if (t > 0.005 && t < 0.38) {
            double clearanceY = (cushionTopHeight + shaftHalfRadius) - cueTipHeight;
            if (clearanceY > 0.0) {
                double reqAngle = std::atan2(clearanceY, std::max(0.055, t));
                minElevRad = std::max(minElevRad, std::min(reqAngle, 18.0 * (kPi / 180.0)));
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
    // Clamp to a practical elevation ceiling (max 60 deg)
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

TableState TableGeometry::createHeyballRack(uint64_t seed) const {
    TableState state{};
    const double R = spec_.ballRadius;

    for (int i = 0; i < kMaxBalls; ++i) {
        BallState& b = state.balls[i];
        b.id = i;
        b.number = 0;
        b.color = BallColor::Red;
        b.group = BallGroup::SnookerRed;
        b.pos = {0.0, R, 0.0};
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.orientation = {1.0, 0.0, 0.0, 0.0};
        b.pocketed = true;
        b.inTable = false;
        b.pocketIndex = -1;
        b.dropAnim = 0.0;
        b.pocketEntryVel = {0.0, 0.0, 0.0};
    }

    auto place = [&](int id, int number, BallGroup group, BallColor color, const Vec2& xz) {
        BallState& b = state.balls[id];
        b.id = id;
        b.number = number;
        b.group = group;
        b.color = color;
        b.pos = {xz.x, R, xz.z};
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.orientation = {1.0, 0.0, 0.0, 0.0};
        b.pocketed = false;
        b.inTable = true;
        b.pocketIndex = -1;
        b.dropAnim = 0.0;
        b.pocketEntryVel = {0.0, 0.0, 0.0};
    };

    const double cueZ = std::min(spec_.headStringZ + 0.12, spec_.halfLength() - 3.0 * R);
    place(kCueBallId, 0, BallGroup::Cue, BallColor::Cue, {0.0, cueZ});

    // Build 15 triangle slot positions with apex on footSpotZ
    const double spacing = 2.0 * R + 0.0002;
    const double rowDz = 0.5 * kSqrt3 * spacing;
    std::array<Vec2, 15> slots{};
    int idx = 0;
    for (int row = 0; row < 5; ++row) {
        double z = spec_.footSpotZ - row * rowDz;
        double startX = -0.5 * row * spacing;
        for (int col = 0; col <= row; ++col) {
            slots[idx++] = {startX + col * spacing, z};
        }
    }

    uint64_t rng = seed ? seed : 1ULL;
    std::array<int, 7> solids = {1, 2, 3, 4, 5, 6, 7};
    std::array<int, 7> stripes = {9, 10, 11, 12, 13, 14, 15};
    deterministicShuffle(solids, rng);
    deterministicShuffle(stripes, rng);

    std::array<int, 15> slotBall{};
    slotBall[4] = 8; // Center of triangle (row 2, col 1)

    // Rear corners (row 4 col 0 = index 10, row 4 col 4 = index 14): 1 solid + 1 stripe
    const bool solidOnLeft = (splitmix64(rng) & 1ULL) == 0ULL;
    slotBall[10] = solidOnLeft ? solids[0] : stripes[0];
    slotBall[14] = solidOnLeft ? stripes[0] : solids[0];

    std::array<int, 12> remaining{};
    for (int i = 0; i < 6; ++i) {
        remaining[i] = solids[i + 1];
        remaining[6 + i] = stripes[i + 1];
    }
    deterministicShuffle(remaining, rng);

    int remIdx = 0;
    for (int s = 0; s < 15; ++s) {
        if (s == 4 || s == 10 || s == 14) continue;
        slotBall[s] = remaining[remIdx++];
    }

    for (int s = 0; s < 15; ++s) {
        const int num = slotBall[s];
        BallGroup grp = (num == 8) ? BallGroup::Eight
                       : (num <= 7 ? BallGroup::Solid : BallGroup::Stripe);
        place(num, num, grp, poolBallFallbackColor(num), slots[s]);
    }

    return state;
}

TableState TableGeometry::createNineBallRack(uint64_t seed, bool nineOnSpot) const {
    TableState state{};
    const double R = spec_.ballRadius;

    for (int i = 0; i < kMaxBalls; ++i) {
        BallState& b = state.balls[i];
        b.id = i;
        b.number = 0;
        b.color = BallColor::Red;
        b.group = BallGroup::SnookerRed;
        b.pos = {0.0, R, 0.0};
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.orientation = {1.0, 0.0, 0.0, 0.0};
        b.pocketed = true;
        b.inTable = false;
        b.pocketIndex = -1;
        b.dropAnim = 0.0;
        b.pocketEntryVel = {0.0, 0.0, 0.0};
    }

    auto place = [&](int id, int number, BallGroup group, BallColor color, const Vec2& xz) {
        BallState& b = state.balls[id];
        b.id = id;
        b.number = number;
        b.group = group;
        b.color = color;
        b.pos = {xz.x, R, xz.z};
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.orientation = {1.0, 0.0, 0.0, 0.0};
        b.pocketed = false;
        b.inTable = true;
        b.pocketIndex = -1;
        b.dropAnim = 0.0;
        b.pocketEntryVel = {0.0, 0.0, 0.0};
    };

    const double cueZ = std::min(spec_.headStringZ + 0.12, spec_.halfLength() - 3.0 * R);
    place(kCueBallId, 0, BallGroup::Cue, BallColor::Cue, {0.0, cueZ});

    // Diamond 1-2-3-2-1 rack with 1-ball at apex (footSpotZ) and 9-ball at center (row 2, col 1)
    const double spacing = 2.0 * R + 0.0002;
    const double rowDz = 0.5 * kSqrt3 * spacing;
    constexpr std::array<int, 5> rowCounts = {1, 2, 3, 2, 1};
    const double apexZ = spec_.footSpotZ + (nineOnSpot ? 2.0 * rowDz : 0.0);
    std::array<Vec2, 9> slots{};
    int idx = 0;
    for (int row = 0; row < 5; ++row) {
        const int cnt = rowCounts[row];
        const double z = apexZ - row * rowDz;
        const double startX = -0.5 * (cnt - 1) * spacing;
        for (int col = 0; col < cnt; ++col) {
            slots[idx++] = {startX + col * spacing, z};
        }
    }

    uint64_t rng = seed ? seed : 1ULL;
    std::array<int, 7> middle = {2, 3, 4, 5, 6, 7, 8};
    deterministicShuffle(middle, rng);
    if (nineOnSpot) std::iter_swap(std::find(middle.begin(), middle.end(), 2), middle.end() - 1); // The back slot is last

    std::array<int, 9> slotBall{};
    slotBall[0] = 1; // Apex
    slotBall[4] = 9; // Center of diamond (row 2, col 1)
    int midIdx = 0;
    for (int s = 0; s < 9; ++s) {
        if (s == 0 || s == 4) continue;
        slotBall[s] = middle[midIdx++];
    }

    for (int s = 0; s < 9; ++s) {
        const int num = slotBall[s];
        BallGroup grp = (num == 9) ? BallGroup::Nine
                       : (num == 8 ? BallGroup::Eight : BallGroup::Solid);
        place(num, num, grp, poolBallFallbackColor(num), slots[s]);
    }

    return state;
}

TableState TableGeometry::createSnookerRack() const {
    TableState state{};
    const double R = spec_.ballRadius;

    auto initBall = [&](int id, BallColor color, BallGroup group, const Vec2& xz, bool inTable = true) {
        BallState& b = state.balls[id];
        b.id = id;
        b.number = id;
        b.color = color;
        b.group = group;
        b.pos = {xz.x, R, xz.z};
        b.vel = {0.0, 0.0, 0.0};
        b.angVel = {0.0, 0.0, 0.0};
        b.orientation = {1.0, 0.0, 0.0, 0.0};
        b.pocketed = !inTable;
        b.inTable = inTable;
        b.pocketIndex = -1;
        b.dropAnim = 0.0;
        b.pocketEntryVel = {0.0, 0.0, 0.0};
    };

    // Cue ball starts on default break-off spot inside D
    initBall(kCueBallId, BallColor::Cue, BallGroup::Cue, spotForColor(BallColor::Cue));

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
            initBall(redId++, BallColor::Red, BallGroup::SnookerRed, {x, z});
        }
    }

    // 6 Color balls on official spots
    initBall(kYellowId, BallColor::Yellow, BallGroup::SnookerColor, spotForColor(BallColor::Yellow));
    initBall(kGreenId,  BallColor::Green,  BallGroup::SnookerColor, spotForColor(BallColor::Green));
    initBall(kBrownId,  BallColor::Brown,  BallGroup::SnookerColor, spotForColor(BallColor::Brown));
    initBall(kBlueId,   BallColor::Blue,   BallGroup::SnookerColor, spotForColor(BallColor::Blue));
    initBall(kPinkId,   BallColor::Pink,   BallGroup::SnookerColor, spotForColor(BallColor::Pink));
    initBall(kBlackId,  BallColor::Black,  BallGroup::SnookerColor, spotForColor(BallColor::Black));

    return state;
}

TableState TableGeometry::createStandardRack() const {
    return createSnookerRack();
}

TableState TableGeometry::createPracticeDrill(PracticeDrill drill) const {
    if (drill == PracticeDrill::Standard15Red) {
        return createStandardRack();
    }

    TableState state = createStandardRack();
    const double R = spec_.ballRadius;

    if (drill == PracticeDrill::ColorsClearance) {
        // Remove all 15 reds; leave the 6 colors on their spots and cue ball inside the D
        for (int id = kFirstRedId; id <= kLastRedId; ++id) {
            state.balls[id].inTable = false;
            state.balls[id].pocketed = true;
        }
        Vec2 cueStart{-0.45 * spec_.dRadius, spec_.baulkLineZ() + 0.50 * spec_.dRadius};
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

TableState TableGeometry::createPracticeDrill(int drillIndex) const {
    const int clamped = std::clamp(drillIndex, 0, 2);
    return createPracticeDrill(static_cast<PracticeDrill>(clamped));
}

const char* TableGeometry::pocketName(int index) {
    static constexpr const char* kNames[6] = {"Top-left corner",    "Top-right corner",
                                              "Left side",          "Right side",
                                              "Bottom-left corner", "Bottom-right corner"};
    return index >= 0 && index < 6 ? kNames[index] : "No pocket";
}

} // namespace snooker
