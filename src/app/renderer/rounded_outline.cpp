#include "app/renderer/rounded_outline.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace snooker::renderer {

std::vector<OutlinePoint> roundedOutline(float halfX, float halfZ, float round, int segs) {
    constexpr float kQuarter = 1.57079632679f;
    static constexpr SheetPoint kSign[4] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    std::vector<OutlinePoint> o;
    o.reserve(4u * static_cast<std::size_t>(segs + 1));
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= segs; ++i) {
            const float a = kQuarter * (2.0f + static_cast<float>(c) + static_cast<float>(i) / static_cast<float>(segs));
            const SheetPoint n{std::cos(a), std::sin(a)};
            o.push_back({{kSign[c].x * (halfX - round) + n.x * round, kSign[c].z * (halfZ - round) + n.z * round}, n});
        }
    return o;
}

float insideEdge(SheetPoint p, float halfX, float halfZ, float round) {
    const float ox = halfX - std::fabs(p.x), oz = halfZ - std::fabs(p.z);
    const float cx = round - ox, cz = round - oz;
    return cx > 0.0f && cz > 0.0f ? round - std::hypot(cx, cz) : std::min(ox, oz);
}

std::vector<std::array<SheetPoint, 3>> roundSheet(const std::vector<std::array<SheetPoint, 3>>& sheet, float halfX, float halfZ, float round) {
    if (round <= 0.0f) return sheet;
    constexpr int kSides = 5; // Of a round corner, cut one after the other
    std::vector<std::array<SheetPoint, 3>> out;
    for (const auto& t : sheet) {
        std::vector<SheetPoint> poly(t.begin(), t.end());
        const SheetPoint mid{(t[0].x + t[1].x + t[2].x) / 3.0f, (t[0].z + t[1].z + t[2].z) / 3.0f};
        const float sx = mid.x < 0.0f ? -1.0f : 1.0f, sz = mid.z < 0.0f ? -1.0f : 1.0f;
        const float step = 0.5f * std::numbers::pi_v<float> / kSides;
        for (int k = 0; k < kSides && !poly.empty(); ++k) { // What is left on the inner side of each chord
            const float a = step * (static_cast<float>(k) + 0.5f), nx = sx * std::cos(a), nz = sz * std::sin(a);
            const float edge = nx * sx * (halfX - round) + nz * sz * (halfZ - round) + round * std::cos(0.5f * step);
            const auto over = [&](SheetPoint p) { return nx * p.x + nz * p.z - edge; };
            std::vector<SheetPoint> kept;
            for (std::size_t i = 0; i < poly.size(); ++i) {
                const SheetPoint p = poly[i], q = poly[(i + 1) % poly.size()];
                const float op = over(p), oq = over(q);
                if (op <= 0.0f) kept.push_back(p);
                if ((op < 0.0f && oq > 0.0f) || (op > 0.0f && oq < 0.0f)) {
                    const float u = op / (op - oq);
                    kept.push_back({p.x + (q.x - p.x) * u, p.z + (q.z - p.z) * u});
                }
            }
            poly = std::move(kept);
        }
        for (std::size_t i = 2; i < poly.size(); ++i) out.push_back({poly[0], poly[i - 1], poly[i]});
    }
    return out;
}

CabinetShape cabinetShape(TableKind kind) {
    switch (kind) {
        case TableKind::American: return {0.090f, 0.010f, 0.033f, 0.006f};
        case TableKind::Snooker: return {0.135f, 0.012f, 0.040f, 0.016f};
        case TableKind::Chinese: return {0.070f, 0.012f, 0.006f, 0.002f};
    }
    return {};
}

} // namespace snooker::renderer
