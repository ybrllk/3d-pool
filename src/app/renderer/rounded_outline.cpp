#include "app/renderer/rounded_outline.hpp"

#include <algorithm>
#include <cmath>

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

CabinetShape cabinetShape(TableKind kind) {
    switch (kind) {
        case TableKind::American: return {0.090f, 0.010f, 0.033f, 0.006f};
        case TableKind::Snooker: return {0.135f, 0.012f, 0.055f, 0.016f};
        case TableKind::Chinese: break;
    }
    return {};
}

} // namespace snooker::renderer
