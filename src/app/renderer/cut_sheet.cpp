#include "app/renderer/cut_sheet.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace snooker::renderer {

namespace {

constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;

struct Box {
    float x0, x1, z0, z1;
};

std::vector<float> tidy(std::vector<float> v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end(), [](float a, float b) { return b - a < 1e-6f; }), v.end());
    return v;
}

float angleOf(const SheetPoint& c, const SheetPoint& p) {
    const float a = std::atan2(p.z - c.z, p.x - c.x);
    return a < 0.0f ? a + kTurn : a;
}

} // namespace

std::vector<std::array<SheetPoint, 3>> cutSheet(float halfX, float halfZ, const std::vector<SheetHole>& holes, int corners) {
    // Lines right across the sheet along the sides of a box round each hole
    std::vector<Box> boxes;
    std::vector<float> xs{-halfX, halfX}, zs{-halfZ, halfZ};
    for (const SheetHole& h : holes) {
        const float room = std::min({h.radius * 1.15f, halfX - std::abs(h.at.x), halfZ - std::abs(h.at.z)});
        const Box b{h.at.x - room, h.at.x + room, h.at.z - room, h.at.z + room};
        boxes.push_back(b);
        xs.insert(xs.end(), {b.x0, b.x1});
        zs.insert(zs.end(), {b.z0, b.z1});
    }
    xs = tidy(std::move(xs));
    zs = tidy(std::move(zs));

    std::vector<std::array<SheetPoint, 3>> out;
    for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
        for (std::size_t j = 0; j + 1 < zs.size(); ++j) {
            const float mx = 0.5f * (xs[i] + xs[i + 1]), mz = 0.5f * (zs[j] + zs[j + 1]);
            if (std::any_of(boxes.begin(), boxes.end(), [&](const Box& b) { return mx > b.x0 && mx < b.x1 && mz > b.z0 && mz < b.z1; })) continue;
            const SheetPoint a{xs[i], zs[j]}, b{xs[i], zs[j + 1]}, c{xs[i + 1], zs[j + 1]}, d{xs[i + 1], zs[j]};
            out.push_back({a, b, c});
            out.push_back({a, c, d});
        }
    }

    // Between each hole and its box: round both together, a triangle at every corner of either. The rim goes on to the
    // next corner of the box half way there, or a triangle would lie across the hole.
    for (std::size_t k = 0; k < holes.size(); ++k) {
        const SheetHole& h = holes[k];
        const Box& b = boxes[k];
        std::vector<SheetPoint> rim, box;
        for (int i = 0; i < corners; ++i) {
            const float a = kTurn * static_cast<float>(i) / static_cast<float>(corners);
            rim.push_back({h.at.x + h.radius * std::cos(a), h.at.z + h.radius * std::sin(a)});
        }
        const float eps = 1e-5f;
        for (const float x : xs)
            if (x > b.x0 - eps && x < b.x1 + eps) box.push_back({x, b.z0}), box.push_back({x, b.z1});
        for (const float z : zs)
            if (z > b.z0 + eps && z < b.z1 - eps) box.push_back({b.x0, z}), box.push_back({b.x1, z});
        std::sort(box.begin(), box.end(), [&](const SheetPoint& p, const SheetPoint& q) { return angleOf(h.at, p) < angleOf(h.at, q); });
        const std::size_t nr = rim.size(), nb = box.size();
        const auto rimAt = [&](std::size_t i) { return kTurn * static_cast<float>(i) / static_cast<float>(nr); };
        const auto boxAt = [&](std::size_t i) { return angleOf(h.at, box[i % nb]) + (i >= nb ? kTurn : 0.0f); };
        std::size_t r = 0, o = 0;
        while (r < nr || o < nb) {
            const SheetPoint& p = rim[r % nr];
            const SheetPoint& q = box[o % nb];
            if (o >= nb || (r < nr && rimAt(r + 1) < 0.5f * (boxAt(o) + boxAt(o + 1)))) {
                out.push_back({p, rim[(r + 1) % nr], q});
                ++r;
            } else {
                out.push_back({p, box[(o + 1) % nb], q});
                ++o;
            }
        }
    }
    return out;
}

} // namespace snooker::renderer
