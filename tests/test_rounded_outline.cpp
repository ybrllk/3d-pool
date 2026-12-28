#include "app/renderer/rounded_outline.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>

using namespace snooker;
using namespace snooker::renderer;
using Catch::Matchers::WithinAbs;

TEST_CASE("Every tournament table has round corners", "[renderer][outline]") {
    CHECK(cabinetShape(TableKind::Snooker).round > 0.10f);
    CHECK(cabinetShape(TableKind::American).round > 0.06f);
    CHECK(cabinetShape(TableKind::Chinese).round > 0.06f);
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
    std::vector<TableSpec> tables;
    for (const GameRulesetType game : {GameRulesetType::Heyball, GameRulesetType::AmericanEightBall, GameRulesetType::ChineseNineBall, GameRulesetType::Snooker})
        for (const PocketSize pockets : {PocketSize::Pro, PocketSize::Club, PocketSize::Standard})
            tables.push_back(tableSpecFor(game, TableSizeOption::WPBSA_12ft, pockets));
    for (const TableSpec& spec : tables) {
        const CabinetShape shape = cabinetShape(spec.kind);
        const float hx = static_cast<float>(spec.outerWidth * 0.5), hz = static_cast<float>(spec.outerLength * 0.5);
        const float sx = hx - shape.clothIn, sz = hz - shape.clothIn;
        const TableGeometry geom(spec);
        std::vector<SheetHole> holes;
        for (const auto& p : geom.pockets())
            holes.push_back({{static_cast<float>(p.dropCenter.x), static_cast<float>(p.dropCenter.z)}, static_cast<float>(p.dropRadius + spec.pocketEdgeRadius)});
        const auto area = [](const std::vector<std::array<SheetPoint, 3>>& sheet) {
            double sum = 0.0;
            for (const auto& t : sheet) sum += 0.5 * std::abs((double(t[1].x) - t[0].x) * (double(t[2].z) - t[0].z) - (double(t[2].x) - t[0].x) * (double(t[1].z) - t[0].z));
            return sum;
        };
        const auto square = cutSheet(sx, sz, holes, 80), round = roundSheet(square, sx, sz, shape.round - shape.clothIn);
        const double corner = std::pow(shape.round - shape.clothIn, 2.0), gone = area(square) - area(round);
        CHECK(gone > 4.0 * corner * (1.0 - 0.7854)); // The four corners of the square and nothing else
        CHECK(gone < 4.0 * corner * (1.0 - 0.7725));
        bool behind = true, clear = true;
        for (const auto& t : round)
            for (const SheetPoint& p : t) {
                behind = behind && insideEdge(p, hx, hz, shape.round) > shape.skin; // Behind the side of the table
                for (const SheetHole& h : holes) clear = clear && std::hypot(p.x - h.at.x, p.z - h.at.z) > h.radius - 1e-5f;
            }
        CHECK(behind);
        CHECK(clear);
        for (const auto& p : geom.pockets()) {
            const float r = static_cast<float>(p.dropRadius + spec.pocketEdgeRadius);
            CHECK(std::abs(static_cast<float>(p.dropCenter.x)) + r < sx);
            CHECK(std::abs(static_cast<float>(p.dropCenter.z)) + r < sz);
            CHECK(insideEdge({static_cast<float>(p.dropCenter.x), static_cast<float>(p.dropCenter.z)}, hx, hz, shape.round) > r + (spec.kind == TableKind::American ? 0.020f : 0.012f)); // Room for the rim
        }
    }
}
