#include "app/renderer/cut_sheet.hpp"
#include "app/renderer/rounded_outline.hpp"
#include "core/table_geometry.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using namespace snooker;
using namespace snooker::renderer;

namespace {
double area(const std::array<SheetPoint, 3>& t) {
    return 0.5 * std::abs((double(t[1].x) - t[0].x) * (double(t[2].z) - t[0].z) - (double(t[2].x) - t[0].x) * (double(t[1].z) - t[0].z));
}
} // namespace

TEST_CASE("The cloth over the slate has a round hole at each pocket and no other gap", "[renderer][sheet]") {
    for (const TableSpec& spec : {TableSpec::joyQ8Heyball(), TableSpec::americanNineFoot(), TableSpec::wpbsa12ftSnooker()}) {
        const TableGeometry geom(spec);
        const float hx = static_cast<float>(spec.outerWidth * 0.5) - cabinetShape(spec.kind).clothIn, hz = static_cast<float>(spec.outerLength * 0.5) - cabinetShape(spec.kind).clothIn;
        std::vector<SheetHole> holes;
        for (const auto& p : geom.pockets())
            holes.push_back({{static_cast<float>(p.dropCenter.x), static_cast<float>(p.dropCenter.z)}, static_cast<float>(p.dropRadius + spec.pocketEdgeRadius)});
        const int corners = 80;
        const auto sheet = cutSheet(hx, hz, holes, corners);

        double covered = 0.0, cut = 0.0;
        for (const auto& t : sheet) covered += area(t);
        for (const SheetHole& h : holes) cut += 0.5 * corners * h.radius * h.radius * std::sin(2.0 * 3.14159265358979 / corners);
        CHECK(std::abs(covered - (4.0 * hx * hz - cut)) < 1e-5); // All of it, and nothing twice

        bool clear = true, whole = true;
        for (const auto& t : sheet) {
            const SheetPoint mid{(t[0].x + t[1].x + t[2].x) / 3.0f, (t[0].z + t[1].z + t[2].z) / 3.0f};
            for (const SheetHole& h : holes) clear = clear && std::hypot(mid.x - h.at.x, mid.z - h.at.z) > h.radius * std::cos(3.1416f / corners) - 1e-5f;
            for (int e = 0; e < 3; ++e) { // No corner of another triangle part of the way along an edge
                const SheetPoint a = t[static_cast<std::size_t>(e)], b = t[static_cast<std::size_t>((e + 1) % 3)];
                const double len = std::hypot(double(b.x) - a.x, double(b.z) - a.z);
                if (len < 1e-6) continue;
                for (const auto& u : sheet)
                    for (const SheetPoint& p : u) {
                        const double along = ((double(p.x) - a.x) * (double(b.x) - a.x) + (double(p.z) - a.z) * (double(b.z) - a.z)) / len;
                        const double off = std::abs((double(p.x) - a.x) * (double(b.z) - a.z) - (double(p.z) - a.z) * (double(b.x) - a.x)) / len;
                        whole = whole && !(along > 1e-4 && along < len - 1e-4 && off < 1e-7);
                    }
            }
        }
        CHECK(clear);
        CHECK(whole);
    }
}
