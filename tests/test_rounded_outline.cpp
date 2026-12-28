#include "app/renderer/rounded_outline.hpp"
#include "core/table_geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>

using namespace snooker;
using namespace snooker::renderer;
using Catch::Matchers::WithinAbs;

TEST_CASE("The snooker and the American table have round corners; the Chinese ones keep theirs", "[renderer][outline]") {
    CHECK(cabinetShape(TableKind::Snooker).round > 0.10f);
    CHECK(cabinetShape(TableKind::American).round > 0.06f);
    CHECK(cabinetShape(TableKind::Chinese).round == 0.0f);
    CHECK(cabinetShape(TableKind::Chinese).clothIn == 0.0f);
}

TEST_CASE("A rounded outline touches all four sides and turns evenly, without a point at the corner", "[renderer][outline]") {
    const float hx = 1.059f, hz = 1.9545f, r = 0.135f;
    const int segs = 16;
    const auto o = roundedOutline(hx, hz, r, segs);
    REQUIRE(o.size() == 4u * (segs + 1));
    float maxX = 0.0f, maxZ = 0.0f;
    for (std::size_t i = 0; i < o.size(); ++i) {
        const auto &p = o[i], &q = o[(i + 1) % o.size()];
        maxX = std::max(maxX, std::abs(p.at.x));
        maxZ = std::max(maxZ, std::abs(p.at.z));
        CHECK_THAT(std::hypot(p.out.x, p.out.z), WithinAbs(1.0, 1e-5));
        CHECK_THAT(insideEdge(p.at, hx, hz, r), WithinAbs(0.0, 1e-5)); // On the edge
        CHECK_THAT(insideEdge({p.at.x - 0.03f * p.out.x, p.at.z - 0.03f * p.out.z}, hx, hz, r), WithinAbs(0.03, 1e-5));
        CHECK(p.out.x * q.out.x + p.out.z * q.out.z > std::cos(3.1416f * 0.5f / segs) - 1e-4f); // No sharp turn
    }
    CHECK_THAT(maxX, WithinAbs(hx, 1e-5));
    CHECK_THAT(maxZ, WithinAbs(hz, 1e-5));
    CHECK(insideEdge({hx, hz}, hx, hz, r) < -0.05f); // The old sharp corner is well outside
}

TEST_CASE("Outlines of different sizes have the same number of points, so that strips can join them", "[renderer][outline]") {
    CHECK(roundedOutline(1.0f, 2.0f, 0.1f, 8).size() == roundedOutline(0.8f, 1.8f, 0.0f, 8).size());
}

TEST_CASE("Under a rounded rail the cloth sheet stays hidden and still goes round every pocket", "[renderer][outline]") {
    for (const TableSpec& spec : {TableSpec::americanNineFoot(), TableSpec::wpbsa12ftSnooker()}) {
        const CabinetShape shape = cabinetShape(spec.kind);
        const float hx = static_cast<float>(spec.outerWidth * 0.5), hz = static_cast<float>(spec.outerLength * 0.5);
        const float sx = hx - shape.clothIn, sz = hz - shape.clothIn;
        CHECK(insideEdge({sx, sz}, hx, hz, shape.round) > shape.skin); // Its corner is behind the side of the table
        const TableGeometry geom(spec);
        for (const auto& p : geom.pockets()) {
            const float r = static_cast<float>(p.dropRadius + spec.pocketEdgeRadius);
            CHECK(std::abs(static_cast<float>(p.dropCenter.x)) + r < sx);
            CHECK(std::abs(static_cast<float>(p.dropCenter.z)) + r < sz);
            CHECK(insideEdge({static_cast<float>(p.dropCenter.x), static_cast<float>(p.dropCenter.z)}, hx, hz, shape.round) > r + 0.02f); // Room for the rim
        }
    }
}
